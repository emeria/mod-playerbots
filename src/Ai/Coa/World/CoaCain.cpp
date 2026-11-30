/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

/*
 * CoA home (emeria/coa-home-server#194): Deckard Cain, an NPC beside each city's guild master
 * (data/sql/world/updates/2026_11_30_00_coa_deckard_cain.sql). His menu lists the bot guilds of the player's side,
 * the themed ones first with what each is, and the players' guild (AiPlayerbot.CoaCain.HomeGuild). A pick moves the
 * player there at once: he leaves the guild he is in after a yes/no, and is added with no invitation.
 *
 * Because there is no invitation, the checks an invitation gets are made here, when the menu is drawn and again on
 * the pick (CoaCainRules::Check): the side, a themed guild's race list (#184: only a Murloc sees and joins a Murloc
 * tribe) and a leveling guild's level range. A guild's own size for random bots (max_members) does not count
 * against a player: the bots' fill stops one earlier.
 *
 * A join is written to playerbots_guild_choices, which the home-guild task of coa-home-server reads so that it
 * leaves the character in the guild it chose.
 */

#include "CoaCainRules.h"
#include "CoaLevelingGuildRules.h"
#include "CoaPermanent.h"
#include "CoaWorldGuildAskRules.h"

#include "CharacterCache.h"
#include "Config.h"
#include "Creature.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Guild.h"
#include "GuildMgr.h"
#include "Player.h"
#include "PlayerbotAIConfig.h"
#include "ScriptMgr.h"
#include "ScriptedGossip.h"
#include "SharedDefines.h"
#include "World.h"
#include "WorldSession.h"

#include <algorithm>
#include <ctime>
#include <mutex>
#include <string>
#include <vector>

namespace
{
using namespace CoaCainRules;

enum Sender : uint32
{
    SENDER_MAIN = 1,  // the first menu
    SENDER_PAGE = 2,  // a page of the guilds without a theme; the action is the page
    SENDER_JOIN = 3   // the action is the guild's id
};

struct Settings
{
    bool enabled = true;
    std::string homeGuild = "There Is No Cow Level";
};
Settings settings;

void LoadSettings()
{
    settings.enabled = sConfigMgr->GetOption<bool>("AiPlayerbot.CoaCain.Enable", true);
    settings.homeGuild = sConfigMgr->GetOption<std::string>("AiPlayerbot.CoaCain.HomeGuild", "There Is No Cow Level");
}

Guild* HomeGuild()
{
    return settings.homeGuild.empty() ? nullptr : sGuildMgr->GetGuildByName(settings.homeGuild);
}

Pick Describe(Player* player, Guild* guild)
{
    Pick pick;
    if (!guild)
        return pick;
    uint32 const id = guild->GetId();
    ObjectGuid const leader = guild->GetLeaderGUID();
    CoaPermanent::GuildTheme const theme = CoaPermanent::ThemeOf(id);

    pick.exists = true;
    pick.home = guild == HomeGuild();
    pick.botLed = sPlayerbotAIConfig.IsInRandomAccountList(sCharacterCache->GetCharacterAccountIdByGuid(leader));
    pick.sameSide = sCharacterCache->GetCharacterTeamByGuid(leader) == uint32(player->GetTeamId()) ||
                    (pick.home && sWorld->getBoolConfig(CONFIG_ALLOW_TWO_SIDE_INTERACTION_GUILD));
    pick.raceAllowed = CoaPermanent::RaceAllowed(id, player->getRace());
    pick.levelFits = CoaLevelingGuildRules::MayRecruit(theme.theme, player->GetLevel(), theme.minLevel, theme.maxLevel);
    pick.hasPlace = CoaWorldGuildAskRules::GuildHasPlace(guild->GetMemberSize(),
                                                         sWorld->getIntConfig(CONFIG_GUILD_MEMBER_LIMIT));
    pick.current = player->GetGuildId() == id;
    if (Guild* own = sGuildMgr->GetGuildById(player->GetGuildId()))
        pick.leadsOwn = own->GetLeaderGUID() == player->GetGUID();
    return pick;
}

std::string ThemeTextOf(Player* player, uint32 guildId)
{
    CoaPermanent::GuildTheme const theme = CoaPermanent::ThemeOf(guildId);
    std::vector<std::string> names;
    for (uint8 race : theme.races)
        if (ChrRacesEntry const* entry = sChrRacesStore.LookupEntry(race))
            if (char const* name = entry->name[player->GetSession()->GetSessionDbcLocale()])
                names.emplace_back(name);
    return ThemeText(theme.theme, theme.minLevel, theme.maxLevel, CoaPermanentRules::RaceNamesText(names));
}

// Every guild's id. The guild manager has no list to walk, so the ids are read from the database, at most once
// in GUILD_IDS_SECONDS: a guild founded since shows up in his menu that much later.
constexpr time_t GUILD_IDS_SECONDS = 30;
std::vector<uint32> GuildIds()
{
    static std::mutex lock;
    static std::vector<uint32> ids;
    static time_t readAt = 0;

    std::lock_guard<std::mutex> guard(lock);
    time_t const now = time(nullptr);
    if (!readAt || now - readAt >= GUILD_IDS_SECONDS)
    {
        ids.clear();
        if (QueryResult result = CharacterDatabase.Query("SELECT guildid FROM guild"))
        {
            do
            {
                ids.push_back(result->Fetch()[0].Get<uint32>());
            } while (result->NextRow());
        }
        readAt = now;
    }
    return ids;
}

struct Line
{
    uint32 guildId = 0;
    uint8 theme = 0;  // CoaPermanentRules::Theme; 0: no theme
    std::string name;
};

// The bot guilds he shows this player: the themed ones in the themes' order, the others after them, by name.
std::vector<Line> Lines(Player* player)
{
    std::vector<Line> lines;
    Guild* const home = HomeGuild();
    for (uint32 id : GuildIds())
    {
        Guild* guild = sGuildMgr->GetGuildById(id);
        if (!guild || guild == home || !Listed(Describe(player, guild)))
            continue;
        lines.push_back({ id, uint8(CoaPermanent::ThemeOf(id).theme), guild->GetName() });
    }
    std::sort(lines.begin(), lines.end(), [](Line const& a, Line const& b)
    {
        if ((a.theme != 0) != (b.theme != 0))
            return a.theme != 0;
        if (a.theme != b.theme)
            return a.theme < b.theme;
        return a.name < b.name;
    });
    return lines;
}

std::string CurrentGuildName(Player* player)
{
    Guild* guild = sGuildMgr->GetGuildById(player->GetGuildId());
    return guild ? guild->GetName() : "";
}

void AddJoinLine(Player* player, uint32 guildId, std::string const& text, std::string const& guildName)
{
    AddGossipItemFor(player, GOSSIP_ICON_TABARD, text, SENDER_JOIN, guildId,
                     ConfirmText(CurrentGuildName(player), guildName), 0, false);
}

void SendMain(Player* player, Creature* creature)
{
    ClearGossipMenuFor(player);
    std::vector<Line> const lines = Lines(player);
    uint32 themed = 0;
    for (Line const& line : lines)
    {
        if (!line.theme || themed >= PAGE_SIZE)
            continue;
        ++themed;
        AddJoinLine(player, line.guildId, JoinLine(line.name, ThemeTextOf(player, line.guildId)), line.name);
    }
    if (lines.size() > themed)
        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Show me the other bot guilds.", SENDER_PAGE, 0);
    if (Guild* home = HomeGuild())
        if (Listed(Describe(player, home)))
            AddJoinLine(player, home->GetId(), HomeLine(home->GetName()), home->GetName());
    SendGossipMenuFor(player, NPC_TEXT, creature->GetGUID());
}

void SendPage(Player* player, Creature* creature, uint32 page)
{
    ClearGossipMenuFor(player);
    std::vector<Line> plain;
    for (Line const& line : Lines(player))
        if (!line.theme)
            plain.push_back(line);

    Page const shown = PageOf(uint32(plain.size()), page);
    for (uint32 i = shown.first; i < shown.first + shown.lines; ++i)
        AddJoinLine(player, plain[i].guildId, JoinLine(plain[i].name, ""), plain[i].name);
    if (shown.more)
        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Show me more.", SENDER_PAGE, shown.first / PAGE_SIZE + 1);
    AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Back.", SENDER_MAIN, 0);
    SendGossipMenuFor(player, NPC_TEXT, creature->GetGUID());
}

void Join(Player* player, Creature* creature, uint32 guildId)
{
    Guild* guild = sGuildMgr->GetGuildById(guildId);
    Pick const pick = Describe(player, guild);
    Refusal const refusal = Check(pick);
    if (refusal != Refusal::None)
    {
        creature->Whisper(RefusalText(refusal), LANG_UNIVERSAL, player);
        return;
    }

    // The player said yes to leaving. Not a leader (refused above), so the old guild stays whole.
    if (Guild* old = sGuildMgr->GetGuildById(player->GetGuildId()))
        old->HandleLeaveMember(player->GetSession());
    if (player->GetGuildId() || !guild->AddMember(player->GetGUID()))
    {
        creature->Whisper("I could not put you in that guild. Ask me again in a moment.", LANG_UNIVERSAL, player);
        return;
    }

    // For the home-guild task of coa-home-server: the character stays where it chose to be.
    uint32 const low = player->GetGUID().GetCounter();
    if (pick.home)
        PlayerbotsDatabase.Execute("DELETE FROM playerbots_guild_choices WHERE guid = {}", low);
    else
        PlayerbotsDatabase.Execute("REPLACE INTO playerbots_guild_choices (guid, guildid) VALUES ({}, {})", low, guildId);

    creature->Whisper("It is done. You are of " + guild->GetName() + " now.", LANG_UNIVERSAL, player);
}

class CoaCainCreatureScript : public CreatureScript
{
public:
    CoaCainCreatureScript() : CreatureScript("npc_coa_deckard_cain") {}

    bool OnGossipHello(Player* player, Creature* creature) override
    {
        if (!settings.enabled)
        {
            ClearGossipMenuFor(player);
            SendGossipMenuFor(player, NPC_TEXT, creature->GetGUID());
            return true;
        }
        SendMain(player, creature);
        return true;
    }

    bool OnGossipSelect(Player* player, Creature* creature, uint32 sender, uint32 action) override
    {
        if (!settings.enabled)
        {
            CloseGossipMenuFor(player);
            return true;
        }
        switch (sender)
        {
            case SENDER_PAGE:
                SendPage(player, creature, action);
                break;
            case SENDER_JOIN:
                CloseGossipMenuFor(player);
                Join(player, creature, action);
                break;
            default:
                SendMain(player, creature);
                break;
        }
        return true;
    }
};

class CoaCainWorldScript : public WorldScript
{
public:
    CoaCainWorldScript() : WorldScript("CoaCainWorldScript", { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_STARTUP }) {}

    void OnAfterConfigLoad(bool reload) override
    {
        if (reload)
            LoadSettings();
    }
    void OnStartup() override { LoadSettings(); }
};
}  // namespace

void AddSC_coa_cain()
{
    new CoaCainCreatureScript();
    new CoaCainWorldScript();
}
