/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "CoaGuildMaker.h"

#include "CharacterCache.h"
#include "Chat.h"
#include "CoaGuildRosterRules.h"
#include "CoaNamedBuilds.h"
#include "CoaPermanent.h"
#include "DatabaseEnv.h"
#include "Guild.h"
#include "GuildMgr.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "ObjectGuid.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAIConfig.h"
#include "Playerbots.h"
#include "RandomPlayerbotMgr.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>

namespace CoaGuildMaker
{
namespace
{
using CoaPermanentRules::Role;
using CoaPermanentRules::Theme;
using CoaGuildRosterRules::Action;

uint32 const DEFAULT_SIZE = 10;
uint32 const MOST_MEMBERS = 1000;

struct RandomBot
{
    uint32 guid = 0;
    std::string name;
    uint8 race = 0;
    uint8 cls = 0;
    uint32 level = 0;
    uint32 guildId = 0;
    Player* player = nullptr;  // online, with its bot AI
};

ObjectGuid GuidOf(uint32 low) { return ObjectGuid::Create<HighGuid::Player>(low); }

// Every random bot that is not deleted. The guild comes from the online character or the character cache, which
// guild changes update at once, so a fill run right after another sees its changes.
std::vector<RandomBot> RandomBots()
{
    std::vector<RandomBot> bots;
    QueryResult result = CharacterDatabase.Query("SELECT guid, account FROM characters WHERE deleteDate IS NULL");
    if (!result)
        return bots;
    do
    {
        Field* fields = result->Fetch();
        uint32 const low = fields[0].Get<uint32>();
        if (!sPlayerbotAIConfig.IsInRandomAccountList(fields[1].Get<uint32>()))
            continue;
        CharacterCacheEntry const* character = sCharacterCache->GetCharacterCacheByGuid(GuidOf(low));
        if (!character)
            continue;
        RandomBot bot;
        bot.guid = low;
        bot.name = character->Name;
        bot.race = character->Race;
        bot.cls = character->Class;
        bot.level = character->Level;
        bot.guildId = character->GuildId;
        if (Player* player = ObjectAccessor::FindPlayerByLowGUID(low))
        {
            bot.level = player->GetLevel();
            bot.guildId = player->GetGuildId();
            if (GET_PLAYERBOT_AI(player))
                bot.player = player;
        }
        bots.push_back(bot);
    } while (result->NextRow());
    return bots;
}

std::vector<CoaGuildRosterRules::Build> NamedBuilds(std::vector<uint8> const& classes)
{
    std::vector<CoaGuildRosterRules::Build> builds;
    if (QueryResult result = PlayerbotsDatabase.Query("SELECT build_key, class, name FROM playerbots_coa_named_builds"))
    {
        do
        {
            Field* fields = result->Fetch();
            CoaGuildRosterRules::Build build;
            build.key = fields[0].Get<std::string>();
            build.cls = fields[1].Get<uint8>();
            build.name = fields[2].Get<std::string>();
            if (CoaPermanentRules::RaceAllowed(classes, build.cls))
                builds.push_back(build);
        } while (result->NextRow());
    }
    return builds;
}

// The build a bot holds now (CoaNamedBuilds keeps it with the bot), '' for none.
std::string BuildOf(uint32 guid)
{
    return sRandomPlayerbotMgr.GetValue(guid, "coa_named_build") ? sRandomPlayerbotMgr.GetData(guid, "coa_named_build")
                                                                  : "";
}

// Whether a bot of this side, race, class and level suits the guild.
bool Suits(RandomBot const& bot, TeamId team, CoaPermanent::GuildTheme const& themed)
{
    return (team == TEAM_NEUTRAL || Player::TeamIdForRace(bot.race) == team) &&
           CoaPermanentRules::RaceAllowed(themed.races, bot.race) &&
           CoaPermanentRules::RaceAllowed(themed.classes, bot.cls) &&
           (!themed.minLevel || bot.level >= themed.minLevel) && (!themed.maxLevel || bot.level <= themed.maxLevel);
}

// A bot that may be taken from where it is: in no guild, or a plain member of a guild a random bot leads (never a
// themed guild, never a players' guild, never the leader of its guild).
bool Free(RandomBot const& bot)
{
    if (CoaPermanent::IsPermanent(bot.guid))
        return false;
    if (!bot.guildId)
        return true;
    if (CoaPermanent::IsThemed(bot.guildId))
        return false;
    Guild* guild = sGuildMgr->GetGuildById(bot.guildId);
    if (!guild || guild->GetLeaderGUID() == GuidOf(bot.guid))
        return false;
    CharacterCacheEntry const* leader = sCharacterCache->GetCharacterCacheByGuid(guild->GetLeaderGUID());
    return leader && sPlayerbotAIConfig.IsInRandomAccountList(leader->AccountId);
}

void LeaveGuild(RandomBot const& bot)
{
    if (!bot.guildId)
        return;
    if (Guild* old = sGuildMgr->GetGuildById(bot.guildId))
        old->DeleteMember(GuidOf(bot.guid), false, false, false);
}

// The side of a guild with no race list: its leader's.
TeamId TeamOf(Guild* guild, CoaPermanent::GuildTheme const& themed)
{
    if (!themed.races.empty())
        return TEAM_NEUTRAL;
    CharacterCacheEntry const* leader = sCharacterCache->GetCharacterCacheByGuid(guild->GetLeaderGUID());
    return leader ? Player::TeamIdForRace(leader->Race) : TEAM_NEUTRAL;
}

// Gives a named build by guid, as ".playerbots coa build guid" does. True when it waits for the bot's next login.
bool GiveBuild(RandomBot const& bot, std::string const& key)
{
    if (key.empty())
        return false;
    if (Player* player = ObjectAccessor::FindPlayerByLowGUID(bot.guid))
        if (GET_PLAYERBOT_AI(player))
        {
            CoaNamedBuildCommand(player, key);
            return false;
        }
    CoaNamedBuildForOffline(bot.guid, bot.cls, key);
    return true;
}

void Fill(ChatHandler* handler, Guild* guild, CoaPermanent::GuildTheme const& themed)
{
    uint32 const id = guild->GetId();
    std::vector<CoaGuildRosterRules::Build> const builds = NamedBuilds(themed.classes);
    if (builds.empty())
    {
        handler->PSendSysMessage("{}: no named builds{} (playerbots_coa_named_builds), so it was not filled.",
                                 guild->GetName(), themed.classes.empty() ? "" : " of its classes");
        return;
    }
    TeamId const team = TeamOf(guild, themed);

    std::vector<RandomBot> const bots = RandomBots();
    std::map<uint32, RandomBot const*> byGuid;
    std::vector<CoaGuildRosterRules::Bot> members;
    std::vector<CoaGuildRosterRules::Bot> candidates;
    for (RandomBot const& bot : bots)
    {
        byGuid[bot.guid] = &bot;
        CoaGuildRosterRules::Bot row;
        row.guid = bot.guid;
        row.cls = bot.cls;
        row.level = bot.level;
        row.online = bot.player != nullptr;
        row.permanent = CoaPermanent::IsPermanent(bot.guid);
        if (bot.guildId == id)
        {
            Guild::Member const* member = guild->GetMember(GuidOf(bot.guid));
            row.rank = member ? int(member->GetRankId()) : 99;
            row.build = BuildOf(bot.guid);
            members.push_back(row);
        }
        else if (Suits(bot, team, themed) && Free(bot))
            candidates.push_back(row);
    }

    // Members that are not random bots (real players, altbots) take their places first.
    uint32 const botMembers = uint32(members.size());
    uint32 const others = guild->GetMemberSize() > botMembers ? guild->GetMemberSize() - botMembers : 0;
    uint32 const size = themed.maxMembers > others ? themed.maxMembers - others : 0;
    std::vector<std::string> prefer;
    if (themed.theme == Theme::Pvp)
        prefer = {"Battleground", "Arena", "PvP"};

    std::vector<CoaGuildRosterRules::Row> const roster =
        CoaGuildRosterRules::Select(members, candidates, builds, size, prefer);

    std::map<Action, uint32> counts;
    uint32 staying = 0;
    uint32 pending = 0;
    for (CoaGuildRosterRules::Row const& row : roster)
    {
        ++counts[row.action];
        if (row.action != Action::Remove)
            ++staying;
        auto const found = byGuid.find(row.guid);
        if (found == byGuid.end())
            continue;
        RandomBot const& bot = *found->second;
        switch (row.action)
        {
            case Action::Remove:
                guild->DeleteMember(GuidOf(bot.guid), false, true, false);
                break;
            case Action::Invite:
                LeaveGuild(bot);
                if (!guild->AddMember(GuidOf(bot.guid)))
                {
                    --staying;
                    break;
                }
                pending += GiveBuild(bot, row.build) ? 1 : 0;
                break;
            case Action::Build:
                pending += GiveBuild(bot, row.build) ? 1 : 0;
                break;
            default:
                break;
        }
    }

    std::string changes;
    for (Action action : {Action::Keep, Action::Build, Action::Invite, Action::Remove})
        if (counts[action])
            changes += (changes.empty() ? "" : ", ") + std::to_string(counts[action]) + " " +
                       CoaGuildRosterRules::ActionName(action);
    handler->PSendSysMessage("{}: {} of {} members ({}).", guild->GetName(), staying + others, themed.maxMembers,
                             changes.empty() ? "no change" : changes);
    if (staying + others < themed.maxMembers)
        handler->PSendSysMessage("{}: not enough free bots of its side, races, classes and levels to reach {}.",
                                 guild->GetName(), themed.maxMembers);
    if (pending)
        handler->PSendSysMessage("{}: {} offline bots take their build at their next login.", guild->GetName(), pending);
    LOG_INFO("playerbots", "coa: guild {} (id {}) filled, {} of {} members", guild->GetName(), id, staying + others,
             themed.maxMembers);
}

std::string Lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return text;
}

uint32 Number(std::vector<std::string> const& words, std::size_t index, uint32 fallback, uint32 most)
{
    if (index >= words.size() || words[index].empty())
        return fallback;
    return std::min<uint32>(most, uint32(std::strtoul(words[index].c_str(), nullptr, 10)));
}
}  // namespace

bool HandleCreate(ChatHandler* handler, std::vector<std::string> const& words)
{
    if (words.size() < 4)
    {
        handler->SendSysMessage(CREATE_USAGE);
        return true;
    }
    std::string const& name = words[1];
    if (Guild* existing = sGuildMgr->GetGuildByName(name))
    {
        handler->PSendSysMessage("A guild is already named {}.{}", existing->GetName(),
                                 CoaPermanent::IsThemed(existing->GetId()) ? " Fill it with \"theme fill\"." : "");
        return true;
    }
    if (!sObjectMgr->IsValidCharterName(name))
    {
        handler->PSendSysMessage("{} can't be a guild name.", name);
        return true;
    }
    std::string const side = Lower(words[2]);
    TeamId team = TEAM_NEUTRAL;
    if (side == "alliance")
        team = TEAM_ALLIANCE;
    else if (side == "horde")
        team = TEAM_HORDE;
    else
    {
        handler->SendSysMessage("The side is alliance or horde.");
        return true;
    }

    CoaPermanent::GuildTheme themed;
    themed.theme = CoaPermanentRules::ParseTheme(Lower(words[3]));
    if (themed.theme == Theme::None)
    {
        handler->SendSysMessage("The theme is raid, leveling, merchant or pvp.");
        return true;
    }
    themed.maxMembers = Number(words, 4, DEFAULT_SIZE, MOST_MEMBERS);
    themed.minLevel = Number(words, 5, 0, 255);
    themed.maxLevel = Number(words, 6, 0, 255);
    themed.races = words.size() > 7 ? CoaPermanentRules::ParseRaces(words[7]) : std::vector<uint8>{};
    themed.classes = words.size() > 8 ? CoaPermanentRules::ParseRaces(words[8]) : std::vector<uint8>{};
    themed.openToRandom = Number(words, 9, 0, 1) != 0;
    if (!themed.maxMembers)
    {
        handler->SendSysMessage("The size is at least 1.");
        return true;
    }
    for (uint8 race : themed.races)
        if (Player::TeamIdForRace(race) != team)
        {
            handler->PSendSysMessage("Race {} is not of the {} side.", race, side);
            return true;
        }

    // The leader: an online bot that suits the guild and is free to move, the highest level first.
    std::vector<RandomBot> const bots = RandomBots();
    RandomBot const* leader = nullptr;
    for (RandomBot const& bot : bots)
        if (bot.player && Suits(bot, team, themed) && Free(bot) && (!leader || bot.level > leader->level))
            leader = &bot;
    if (!leader)
    {
        handler->SendSysMessage("No random bot of that side, races, classes and levels is online to lead the guild. "
                                "Try again when more bots are online, or widen the choice.");
        return true;
    }

    LeaveGuild(*leader);
    Guild* guild = new Guild;
    if (!guild->Create(leader->player, name))
    {
        delete guild;
        handler->PSendSysMessage("The guild {} could not be made.", name);
        return true;
    }
    sGuildMgr->AddGuild(guild);
    uint32 const id = guild->GetId();

    // The leader stays: permanent, so no re-roll, purge or logout timer takes it from the guild.
    PlayerbotsDatabase.Execute(
        "REPLACE INTO playerbots_permanent_bots (guid, role, note) VALUES ({}, 'leader', 'theme create')", leader->guid);
    CoaPermanent::SetPermanent(leader->guid, Role::Leader);

    PlayerbotsDatabase.Execute(
        "INSERT INTO playerbots_themed_guilds (guildid, theme, open_to_random, min_level, max_level, races, max_members, "
        "classes) VALUES ({}, '{}', {}, {}, {}, '{}', {}, '{}')",
        id, CoaPermanentRules::ThemeName(themed.theme), themed.openToRandom ? 1 : 0, themed.minLevel, themed.maxLevel,
        CoaPermanentRules::RacesText(themed.races), themed.maxMembers, CoaPermanentRules::RacesText(themed.classes));
    CoaPermanent::SetTheme(id, themed);
    LOG_INFO("playerbots", "coa: guild {} (id {}) made by theme create, {} theme, leader {} (guid {})", guild->GetName(),
             id, CoaPermanentRules::ThemeName(themed.theme), leader->name, leader->guid);
    handler->PSendSysMessage("{} is made: a {} guild led by {}, {}.", guild->GetName(),
                             CoaPermanentRules::ThemeName(themed.theme), leader->name,
                             themed.openToRandom ? "open to random bots that fit" : "closed to random bots");

    Fill(handler, guild, themed);
    return true;
}

bool HandleFill(ChatHandler* handler, std::vector<std::string> const& words)
{
    if (words.size() < 2)
    {
        handler->SendSysMessage(CREATE_USAGE);
        return true;
    }
    Guild* guild = sGuildMgr->GetGuildByName(words[1]);
    if (!guild)
    {
        handler->PSendSysMessage("No guild is named {}.", words[1]);
        return true;
    }
    CoaPermanent::GuildTheme const themed = CoaPermanent::ThemeOf(guild->GetId());
    if (themed.theme == Theme::None)
    {
        handler->PSendSysMessage("{} has no theme. Give it one first with \"theme set\".", guild->GetName());
        return true;
    }
    if (!themed.maxMembers)
    {
        handler->PSendSysMessage("{} has no size. Give it one first with \"theme size\".", guild->GetName());
        return true;
    }
    Fill(handler, guild, themed);
    return true;
}
}  // namespace CoaGuildMaker
