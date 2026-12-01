/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "CoaPermanent.h"

#include "CharacterCache.h"
#include "CoaGuildMaker.h"
#include "Chat.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "Guild.h"
#include "GuildMgr.h"
#include "Log.h"
#include "ObjectGuid.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAIConfig.h"
#include "RandomPlayerbotMgr.h"

#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>

namespace CoaPermanent
{
namespace
{
using CoaPermanentRules::Role;
using CoaPermanentRules::Theme;

using ThemedGuild = GuildTheme;

// Written on the world thread (startup, reload, the two commands), read from the map update threads too.
std::shared_mutex g_lock;
std::unordered_map<uint32, Role> g_bots;
std::unordered_map<uint32, ThemedGuild> g_guilds;
bool g_on = true;

// Alchemy, blacksmithing, enchanting, engineering, herbalism, inscription, jewelcrafting, leatherworking, mining,
// skinning, tailoring.
uint32 const PRIMARY_PROFESSIONS[] = { 171, 164, 333, 202, 182, 773, 755, 165, 186, 393, 197 };

uint32 Professions(Player* bot)
{
    uint32 count = 0;
    for (uint32 skill : PRIMARY_PROFESSIONS)
        if (bot->HasSkill(skill))
            ++count;
    return count;
}

std::string NameOf(uint32 guidLow)
{
    std::string name;
    if (!sCharacterCache->GetCharacterNameByGuid(ObjectGuid::Create<HighGuid::Player>(guidLow), name))
        name = "guid " + std::to_string(guidLow);
    return name;
}

// The SQL text of a name or note: quotes and backslashes are dropped, since the queries here are built as text.
std::string Plain(std::string text)
{
    text.erase(std::remove_if(text.begin(), text.end(), [](char c) { return c == '\'' || c == '"' || c == '\\'; }),
               text.end());
    return text;
}
}  // namespace

void Load()
{
    bool const on = sConfigMgr->GetOption<bool>("AiPlayerbot.Permanent.Enable", true);
    std::unordered_map<uint32, Role> bots;
    std::unordered_map<uint32, ThemedGuild> guilds;

    if (on)
    {
        if (QueryResult result = PlayerbotsDatabase.Query("SELECT guid, role FROM playerbots_permanent_bots"))
        {
            do
            {
                Field* fields = result->Fetch();
                Role role = CoaPermanentRules::ParseRole(fields[1].Get<std::string>());
                if (role == Role::None)
                    role = Role::Member;
                bots[fields[0].Get<uint32>()] = role;
            } while (result->NextRow());
        }

        // #184 added races and max_members, #255 classes. A database without those updates fails the first query
        // (the error is logged) and is read the older way, so the themed guilds keep their guards either way.
        QueryResult result = PlayerbotsDatabase.Query("SELECT guildid, theme, open_to_random, min_level, max_level, races, "
                                                      "max_members, classes FROM playerbots_themed_guilds");
        bool const withClasses = result != nullptr;
        if (!result)
            result = PlayerbotsDatabase.Query("SELECT guildid, theme, open_to_random, min_level, max_level, races, "
                                              "max_members FROM playerbots_themed_guilds");
        bool const wide = result != nullptr;
        if (!result)
            result = PlayerbotsDatabase.Query(
                "SELECT guildid, theme, open_to_random, min_level, max_level FROM playerbots_themed_guilds");
        if (result)
        {
            do
            {
                Field* fields = result->Fetch();
                ThemedGuild guild;
                guild.theme = CoaPermanentRules::ParseTheme(fields[1].Get<std::string>());
                guild.openToRandom = fields[2].Get<uint8>() != 0;
                guild.minLevel = fields[3].Get<uint8>();
                guild.maxLevel = fields[4].Get<uint8>();
                if (wide)
                {
                    guild.races = CoaPermanentRules::ParseRaces(fields[5].Get<std::string>());
                    guild.maxMembers = fields[6].Get<uint16>();
                }
                if (withClasses)
                    guild.classes = CoaPermanentRules::ParseRaces(fields[7].Get<std::string>());
                if (guild.theme != Theme::None)
                    guilds[fields[0].Get<uint32>()] = guild;
            } while (result->NextRow());
        }
    }

    LOG_INFO("playerbots", "coa: {} permanent bots, {} themed guilds{}", bots.size(), guilds.size(),
             on ? "" : " (AiPlayerbot.Permanent.Enable = 0)");

    std::unique_lock<std::shared_mutex> lock(g_lock);
    g_on = on;
    g_bots.swap(bots);
    g_guilds.swap(guilds);
}

bool IsPermanent(uint32 guidLow)
{
    std::shared_lock<std::shared_mutex> lock(g_lock);
    return g_on && g_bots.count(guidLow) != 0;
}

bool IsPermanent(Player const* bot)
{
    return bot && IsPermanent(bot->GetGUID().GetCounter());
}

Role RoleOf(uint32 guidLow)
{
    std::shared_lock<std::shared_mutex> lock(g_lock);
    if (!g_on)
        return Role::None;
    auto const itr = g_bots.find(guidLow);
    return itr == g_bots.end() ? Role::None : itr->second;
}

bool IsThemed(uint32 guildId)
{
    std::shared_lock<std::shared_mutex> lock(g_lock);
    return g_on && guildId && g_guilds.count(guildId) != 0;
}

GuildTheme ThemeOf(uint32 guildId)
{
    std::shared_lock<std::shared_mutex> lock(g_lock);
    if (!g_on || !guildId)
        return {};
    auto const itr = g_guilds.find(guildId);
    return itr == g_guilds.end() ? GuildTheme{} : itr->second;
}

void SetTheme(uint32 guildId, GuildTheme const& theme)
{
    std::unique_lock<std::shared_mutex> lock(g_lock);
    g_guilds[guildId] = theme;
}

void SetPermanent(uint32 guidLow, Role role)
{
    std::unique_lock<std::shared_mutex> lock(g_lock);
    g_bots[guidLow] = role;
}

bool RaceAllowed(uint32 guildId, uint8 race)
{
    std::shared_lock<std::shared_mutex> lock(g_lock);
    if (!g_on || !guildId)
        return true;
    auto const itr = g_guilds.find(guildId);
    return itr == g_guilds.end() || CoaPermanentRules::RaceAllowed(itr->second.races, race);
}

std::vector<uint32> GuildsOf(Theme theme)
{
    std::vector<uint32> ids;
    std::shared_lock<std::shared_mutex> lock(g_lock);
    if (!g_on)
        return ids;
    for (auto const& [id, guild] : g_guilds)
        if (guild.theme == theme)
            ids.push_back(id);
    return ids;
}

bool MayAssign(uint32 guildId, Player* bot)
{
    ThemedGuild guild;
    {
        std::shared_lock<std::shared_mutex> lock(g_lock);
        if (!g_on)
            return true;
        auto const itr = g_guilds.find(guildId);
        if (itr == g_guilds.end())
            return true;
        guild = itr->second;
    }
    if (!bot || !guild.openToRandom)
        return false;
    // #255: a guild made with a class list takes only those classes. The list is ids, read like the races.
    if (!CoaPermanentRules::RaceAllowed(guild.classes, bot->getClass()))
        return false;
    // #184: a guild with a size of its own is full at that size.
    if (guild.maxMembers)
        if (Guild* found = sGuildMgr->GetGuildById(guildId))
            if (!CoaPermanentRules::HasRoom(found->GetMemberSize(), guild.maxMembers))
                return false;

    uint32 topLevel = sPlayerbotAIConfig.randomBotMaxLevel;
    if (uint32 const cap = sRandomPlayerbotMgr.CoaLevelCap())
        topLevel = std::min(topLevel, cap);
    bool const fits = CoaPermanentRules::FitsGuild(guild.theme, guild.races, bot->getRace(), bot->GetLevel(),
                                                   guild.minLevel, guild.maxLevel, topLevel, Professions(bot));
    return CoaPermanentRules::MayAssign(true, guild.openToRandom, fits);
}

std::vector<uint32> KeptOnline()
{
    std::vector<uint32> kept;
    std::shared_lock<std::shared_mutex> lock(g_lock);
    if (!g_on)
        return kept;
    for (auto const& [guid, role] : g_bots)
        if (CoaPermanentRules::KeepsOnline(role, true))
            kept.push_back(guid);
    return kept;
}

std::string GuidList()
{
    std::string list;
    std::shared_lock<std::shared_mutex> lock(g_lock);
    if (!g_on)
        return list;
    for (auto const& entry : g_bots)
    {
        if (!list.empty())
            list += ",";
        list += std::to_string(entry.first);
    }
    return list;
}

bool HandlePermanentCommand(ChatHandler* handler, char const* args)
{
    std::vector<std::string> const words = CoaPermanentRules::Words(args ? args : "");
    std::string const verb = words.empty() ? "" : words[0];

    if (verb == "list")
    {
        std::vector<std::pair<uint32, Role>> rows;
        {
            std::shared_lock<std::shared_mutex> lock(g_lock);
            rows.assign(g_bots.begin(), g_bots.end());
        }
        handler->PSendSysMessage("{} permanent bots.", rows.size());
        for (auto const& [guid, role] : rows)
            handler->PSendSysMessage("{} ({}), guid {}", NameOf(guid), CoaPermanentRules::RoleName(role), guid);
        return true;
    }

    if ((verb != "add" && verb != "remove") || words.size() < 2)
    {
        handler->SendSysMessage("Usage: .playerbots permanent add <name> [leader|officer|member] | remove <name> | list");
        return true;
    }

    // A name or a guid. Our names can hold a space ("Chrono Dragon"): quote them, or give the guid as the
    // setup script does. The name is tried as written first, since normalizePlayerName lowers the second word.
    std::string name = words[1];
    ObjectGuid guid;
    if (name.find_first_not_of("0123456789") == std::string::npos)
    {
        guid = ObjectGuid::Create<HighGuid::Player>(uint32(std::strtoul(name.c_str(), nullptr, 10)));
        if (!sCharacterCache->GetCharacterCacheByGuid(guid))
            guid = ObjectGuid::Empty;
        else
            name = NameOf(guid.GetCounter());
    }
    else
    {
        guid = sCharacterCache->GetCharacterGuidByName(name);
        if (!guid && normalizePlayerName(name))
            guid = sCharacterCache->GetCharacterGuidByName(name);
    }
    if (!guid)
    {
        handler->PSendSysMessage("No character has the name or guid {}.", words[1]);
        return true;
    }
    uint32 const low = guid.GetCounter();

    if (verb == "remove")
    {
        PlayerbotsDatabase.Execute("DELETE FROM playerbots_permanent_bots WHERE guid = {}", low);
        bool removed = false;
        {
            std::unique_lock<std::shared_mutex> lock(g_lock);
            removed = g_bots.erase(low) != 0;
        }
        handler->PSendSysMessage(removed ? "{} is no longer permanent." : "{} was not permanent.", name);
        return true;
    }

    if (!sPlayerbotAIConfig.IsInRandomAccountList(sCharacterCache->GetCharacterAccountIdByGuid(guid)))
    {
        handler->PSendSysMessage("{} is not a random bot.", name);
        return true;
    }
    Role role = Role::Member;
    if (words.size() > 2)
    {
        role = CoaPermanentRules::ParseRole(words[2]);
        if (role == Role::None)
        {
            handler->SendSysMessage("The role is leader, officer or member.");
            return true;
        }
    }
    std::string note;
    for (std::size_t i = 3; i < words.size(); ++i)
        note += (note.empty() ? "" : " ") + words[i];

    PlayerbotsDatabase.Execute("REPLACE INTO playerbots_permanent_bots (guid, role, note) VALUES ({}, '{}', '{}')", low,
                               CoaPermanentRules::RoleName(role), Plain(note));
    {
        std::unique_lock<std::shared_mutex> lock(g_lock);
        g_bots[low] = role;
    }
    LOG_INFO("playerbots", "coa: {} (guid {}) is a permanent bot, role {}", name, low,
             CoaPermanentRules::RoleName(role));
    handler->PSendSysMessage("{} is permanent ({}).", name, CoaPermanentRules::RoleName(role));
    if (!g_on)
        handler->SendSysMessage("AiPlayerbot.Permanent.Enable is 0: the marker is saved but not used.");
    return true;
}

bool HandleThemeCommand(ChatHandler* handler, char const* args)
{
    std::vector<std::string> const words = CoaPermanentRules::Words(args ? args : "");
    std::string const verb = words.empty() ? "" : words[0];

    if (verb == "list")
    {
        std::vector<std::pair<uint32, ThemedGuild>> rows;
        {
            std::shared_lock<std::shared_mutex> lock(g_lock);
            rows.assign(g_guilds.begin(), g_guilds.end());
        }
        handler->PSendSysMessage("{} themed guilds.", rows.size());
        // GmPanel's Guilds tab reads these lines (#255): keep the order of the fields.
        for (auto const& [id, themed] : rows)
        {
            Guild* guild = sGuildMgr->GetGuildById(id);
            handler->PSendSysMessage("{} (id {}): {}, {}, levels {} to {}, races {}, size {}, classes {}, members {}",
                                     guild ? guild->GetName() : "no such guild", id,
                                     CoaPermanentRules::ThemeName(themed.theme),
                                     themed.openToRandom ? "open to random bots" : "closed to random bots",
                                     themed.minLevel, themed.maxLevel,
                                     themed.races.empty() ? std::string("any")
                                                          : CoaPermanentRules::RacesText(themed.races),
                                     themed.maxMembers,
                                     themed.classes.empty() ? std::string("any")
                                                            : CoaPermanentRules::RacesText(themed.classes),
                                     guild ? guild->GetMemberSize() : 0);
        }
        return true;
    }

    // #255: make a guild and fill it, or fill it again.
    if (verb == "create")
        return CoaGuildMaker::HandleCreate(handler, words);
    if (verb == "fill")
        return CoaGuildMaker::HandleFill(handler, words);

    bool const known = verb == "set" || verb == "clear" || verb == "races" || verb == "size" || verb == "classes" ||
                       verb == "open";
    if (!known || words.size() < 2 || (verb != "clear" && words.size() < 3))
    {
        handler->SendSysMessage("Usage: .playerbots theme set \"<guild>\" <raid|leveling|merchant|pvp> [open 0|1] "
                                "[min level] [max level] | races \"<guild>\" <30,31|none> | size \"<guild>\" <members> "
                                "| classes \"<guild>\" <1,2|none> | open \"<guild>\" <0|1> | clear \"<guild>\" | list");
        handler->SendSysMessage(CoaGuildMaker::CREATE_USAGE);
        return true;
    }

    Guild* guild = sGuildMgr->GetGuildByName(words[1]);
    if (!guild)
    {
        handler->PSendSysMessage("No guild is named {}.", words[1]);
        return true;
    }
    uint32 const id = guild->GetId();

    if (verb == "clear")
    {
        PlayerbotsDatabase.Execute("DELETE FROM playerbots_themed_guilds WHERE guildid = {}", id);
        {
            std::unique_lock<std::shared_mutex> lock(g_lock);
            g_guilds.erase(id);
        }
        handler->PSendSysMessage("{} has no theme now.", guild->GetName());
        return true;
    }

    // What the guild has now: "set" keeps its races and size, and "races" and "size" need a theme to hang on.
    ThemedGuild themed;
    bool hasTheme = false;
    {
        std::shared_lock<std::shared_mutex> lock(g_lock);
        auto const itr = g_guilds.find(id);
        if (itr != g_guilds.end())
        {
            themed = itr->second;
            hasTheme = true;
        }
    }

    // #184: the races the guild takes, and its own size. #255: the classes a fill picks, and open or closed.
    if (verb == "races" || verb == "size" || verb == "classes" || verb == "open")
    {
        if (!hasTheme)
        {
            handler->PSendSysMessage("{} has no theme. Give it one first with \"theme set\".", guild->GetName());
            return true;
        }
        if (verb == "races")
        {
            themed.races = CoaPermanentRules::ParseRaces(words[2]);
            if (themed.races.empty() && words[2] != "none")
            {
                handler->SendSysMessage("The races are race ids with commas between them (30,31), or none.");
                return true;
            }
            PlayerbotsDatabase.Execute("UPDATE playerbots_themed_guilds SET races = '{}' WHERE guildid = {}",
                                       CoaPermanentRules::RacesText(themed.races), id);
            handler->PSendSysMessage("{} takes {}.", guild->GetName(),
                                     themed.races.empty()
                                         ? std::string("every race")
                                         : "only the races " + CoaPermanentRules::RacesText(themed.races));
        }
        else if (verb == "classes")
        {
            themed.classes = CoaPermanentRules::ParseRaces(words[2]);
            if (themed.classes.empty() && words[2] != "none")
            {
                handler->SendSysMessage("The classes are class ids with commas between them (1,8), or none.");
                return true;
            }
            PlayerbotsDatabase.Execute("UPDATE playerbots_themed_guilds SET classes = '{}' WHERE guildid = {}",
                                       CoaPermanentRules::RacesText(themed.classes), id);
            handler->PSendSysMessage("{} takes {}.", guild->GetName(),
                                     themed.classes.empty()
                                         ? std::string("every class")
                                         : "only the classes " + CoaPermanentRules::RacesText(themed.classes));
        }
        else if (verb == "open")
        {
            themed.openToRandom = std::strtoul(words[2].c_str(), nullptr, 10) != 0;
            PlayerbotsDatabase.Execute("UPDATE playerbots_themed_guilds SET open_to_random = {} WHERE guildid = {}",
                                       themed.openToRandom ? 1 : 0, id);
            handler->PSendSysMessage("{} is {}.", guild->GetName(),
                                     themed.openToRandom ? "open to random bots that fit" : "closed to random bots");
        }
        else
        {
            themed.maxMembers = std::min<uint32>(1000, uint32(std::strtoul(words[2].c_str(), nullptr, 10)));
            PlayerbotsDatabase.Execute("UPDATE playerbots_themed_guilds SET max_members = {} WHERE guildid = {}",
                                       themed.maxMembers, id);
            if (themed.maxMembers)
                handler->PSendSysMessage("{} takes random bots up to {} members.", guild->GetName(), themed.maxMembers);
            else
                handler->PSendSysMessage("{} has no size of its own.", guild->GetName());
        }
        std::unique_lock<std::shared_mutex> lock(g_lock);
        g_guilds[id] = themed;
        return true;
    }

    themed.theme = CoaPermanentRules::ParseTheme(words[2]);
    if (themed.theme == Theme::None)
    {
        handler->SendSysMessage("The theme is raid, leveling, merchant or pvp.");
        return true;
    }
    auto const number = [&words](std::size_t index) -> uint32
    {
        return index < words.size() ? std::min<uint32>(255, uint32(std::strtoul(words[index].c_str(), nullptr, 10))) : 0;
    };
    themed.openToRandom = number(3) != 0;
    themed.minLevel = number(4);
    themed.maxLevel = number(5);

    // The settings column (per-theme JSON, written by the setup script), races, max_members and classes are kept as
    // they are.
    PlayerbotsDatabase.Execute(
        "INSERT INTO playerbots_themed_guilds (guildid, theme, open_to_random, min_level, max_level) "
        "VALUES ({}, '{}', {}, {}, {}) ON DUPLICATE KEY UPDATE theme = VALUES(theme), "
        "open_to_random = VALUES(open_to_random), min_level = VALUES(min_level), max_level = VALUES(max_level)",
        id, CoaPermanentRules::ThemeName(themed.theme), themed.openToRandom ? 1 : 0, themed.minLevel, themed.maxLevel);
    {
        std::unique_lock<std::shared_mutex> lock(g_lock);
        g_guilds[id] = themed;
    }
    LOG_INFO("playerbots", "coa: guild {} (id {}) has the theme {}", guild->GetName(), id,
             CoaPermanentRules::ThemeName(themed.theme));
    handler->PSendSysMessage("{} is a {} guild, {}.", guild->GetName(), CoaPermanentRules::ThemeName(themed.theme),
                             themed.openToRandom ? "open to random bots that fit" : "closed to random bots");
    return true;
}
}  // namespace CoaPermanent
