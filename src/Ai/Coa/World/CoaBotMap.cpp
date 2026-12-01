/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// Your bots on the world map (emeria/coa-home-server#116). The protocol and its limits are in CoaBotMapRules.h.
// The chat hook runs in the world thread, as the other SQBW requests do.

#include "CoaBotMap.h"

#include "CoaBotMapRules.h"
#include "DBCStores.h"
#include "GameTime.h"
#include "Group.h"
#include "Map.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotMgr.h"
#include "Playerbots.h"
#include "RandomPlayerbotMgr.h"
#include "ScriptMgr.h"
#include "SharedDefines.h"
#include "WorldSession.h"

#include <map>
#include <unordered_map>
#include <unordered_set>

namespace
{
std::unordered_map<uint64, uint64> lastAnswerMs;  // per player
std::vector<std::string> zoneLines;               // the zone counts, as lines
uint64 zonesMadeMs = 0;

std::string ClassName(Player* bot, Player* reader)
{
    ChrClassesEntry const* entry = sChrClassesStore.LookupEntry(bot->getClass());
    if (!entry)
        return "";
    LocaleConstant const locale = reader->GetSession() ? reader->GetSession()->GetSessionDbcLocale() : LOCALE_enUS;
    char const* name = entry->name[locale];
    if (!name || !*name)
        name = entry->name[LOCALE_enUS];
    return name ? name : "";
}

CoaBotMap::Bot Describe(Player* bot, Player* reader, bool inGroup)
{
    CoaBotMap::Bot b;
    b.name = bot->GetName();
    b.level = bot->GetLevel();
    b.classId = bot->getClass();
    b.className = ClassName(bot, reader);
    b.map = bot->GetMapId();
    b.x = bot->GetPositionX();
    b.y = bot->GetPositionY();
    b.zone = bot->GetZoneId();
    b.inGroup = inGroup;
    Map const* map = bot->GetMap();
    b.state.dead = !bot->IsAlive();
    b.state.fighting = bot->IsInCombat();
    b.state.onTaxi = bot->IsInFlight();
    b.state.battleground = map && map->IsBattleground();
    b.state.arena = map && map->IsBattleArena();
    b.state.raid = map && map->IsRaid();
    b.state.dungeon = map && map->IsDungeon();
    b.state.resting = bot->HasPlayerFlag(PLAYER_FLAGS_RESTING);
    b.state.mounted = bot->IsMounted();
    return b;
}

// The asker's bots: those of its group, then its own alts logged in as bots.
std::vector<CoaBotMap::Bot> BotsOf(Player* player)
{
    std::vector<CoaBotMap::Bot> bots;
    std::unordered_set<uint64> seen;
    auto add = [&](Player* bot, bool inGroup)
    {
        if (!bot || bot == player || !bot->IsInWorld() || IsRealPlayer(bot) || !GET_PLAYERBOT_AI(bot) ||
            bots.size() >= CoaBotMap::MAX_BOTS || !seen.insert(bot->GetGUID().GetRawValue()).second)
            return;
        bots.push_back(Describe(bot, player, inGroup));
    };

    if (Group* group = player->GetGroup())
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            add(ref->GetSource(), true);

    if (PlayerbotMgr* mgr = GET_PLAYERBOT_MGR(player))
        for (auto it = mgr->GetPlayerBotsBegin(); it != mgr->GetPlayerBotsEnd(); ++it)
            add(it->second, false);
    return bots;
}

std::vector<std::string> const& ZoneLines(uint64 nowMs)
{
    if (!CoaBotMap::ZonesStale(zonesMadeMs, nowMs))
        return zoneLines;
    std::map<uint32, uint32> counts;
    for (auto it = sRandomPlayerbotMgr.GetPlayerBotsBegin(); it != sRandomPlayerbotMgr.GetPlayerBotsEnd(); ++it)
        if (Player* bot = it->second)
            if (bot->IsInWorld())
                ++counts[bot->GetZoneId()];
    zoneLines = CoaBotMap::ZoneLines(counts);
    zonesMadeMs = nowMs;
    return zoneLines;
}

class CoaBotMapPlayerScript : public PlayerScript
{
public:
    CoaBotMapPlayerScript() : PlayerScript("CoaBotMapPlayerScript", {PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT, PLAYERHOOK_ON_LOGOUT}) {}

    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 lang, std::string& msg, Player* receiver) override
    {
        if (type != CHAT_MSG_WHISPER || lang != LANG_ADDON || !player || receiver != player)
            return true;
        CoaBotMap::Request const request = CoaBotMap::ParseRequest(msg);
        if (request == CoaBotMap::Request::None)
            return true;
        if (!sPlayerbotAIConfig.coaBotMapAddon)
            return false;  // off: no answer, the addon shows no bots

        uint64 const nowMs = GameTime::GetGameTimeMS().count();
        uint64& last = lastAnswerMs[player->GetGUID().GetRawValue()];
        if (!CoaBotMap::Allowed(last, nowMs))
            return false;  // too many: dropped, no answer
        last = nowMs;

        std::string const prefix = CoaBotMap::PREFIX;
        for (CoaBotMap::Bot const& bot : BotsOf(player))
            player->Whisper(prefix + CoaBotMap::BotLine(bot), LANG_ADDON, player);
        if (request == CoaBotMap::Request::BotsZones && sPlayerbotAIConfig.coaBotMapZoneCounts)
            for (std::string const& line : ZoneLines(nowMs))
                player->Whisper(prefix + line, LANG_ADDON, player);
        player->Whisper(prefix + "-", LANG_ADDON, player);
        return false;
    }

    void OnPlayerLogout(Player* player) override { lastAnswerMs.erase(player->GetGUID().GetRawValue()); }
};
}  // namespace

void AddSC_coa_bot_map() { new CoaBotMapPlayerScript(); }
