/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

/*
 * CoA World: the contested chest (emeria/coa-home-server#258).
 *
 * A GM starts one (.coaworld chest start, or the GmPanel's World PvP tab), or the timer does now and then when it is
 * switched on. A war chest appears at one of the spots below, between the posts of a contested zone or in the
 * Gurubashi Arena, and every real player online is told where it is and when it opens. It stays shut for the
 * countdown, then anyone may open it: the "Opening" cast of its lock (8 seconds) stops at the first hit, so the side
 * that holds the ground takes it. Whoever opens it gets its loot: rare world drops of the spot's levels, from
 * gameobject_loot_template (the chests 994258 to 994260, data/sql/world/updates).
 *
 * PvP bots of both sides are sent to it as for a skirmish: the PvP guild packs out on that continent first, then the
 * members of a PvP guild, then any bot under a PvP ruleset. Once the players have had a minute at the open chest, the
 * bots try to open it too. When it is opened, or nobody has by the end, the bots go home.
 *
 * Written for CoA; no code taken from any other project. World thread only, but for the loot hook (map threads).
 * Config: AiPlayerbot.CoaWorld.ContestedChest.*.
 */

#include "CoaContestedChestRules.h"
#include "CoaWorldPvp.h"

#include "Chat.h"
#include "ChatCommand.h"
#include "Config.h"
#include "GameObject.h"
#include "Log.h"
#include "Map.h"
#include "MapMgr.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"
#include "ScriptMgr.h"
#include "Spell.h"
#include "SpellInfo.h"
#include "StringFormat.h"
#include "WorldSession.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <random>
#include <vector>

using namespace Acore::ChatCommands;

namespace
{
    using namespace CoaWorld;
    using namespace CoaContestedChest;

    constexpr char const* PREFIX = "AiPlayerbot.CoaWorld.ContestedChest.";
    constexpr uint32 TICK_MS = 2 * IN_MILLISECONDS;
    constexpr int64 BOT_TRY_SECONDS = 10;
    // "Opening" (the slow open of lock 1599, the lock of the Gurubashi Arena's chest): 8 s, stopped by direct damage.
    // Every character knows it; the bots are made to cast it.
    constexpr uint32 OPENING_SPELL = 21651;
    constexpr float OPEN_REACH = 4.0f;

    struct Spot
    {
        char const* name;  // for the messages: "between Southshore and Tarren Mill"
        uint32 mapId;
        uint8 minLevel;
        uint8 maxLevel;
        Position alliancePost;
        Position hordePost;
        float chestX;      // 0, 0: on open ground half way between the two posts
        float chestY;
        uint32 chestEntry; // gameobject_template: the loot of these levels
    };

    // The four skirmish fronts (CoaWorldPvp) and the Gurubashi Arena. Coordinates: CoA game_tele and world DB.
    std::vector<Spot> const SPOTS = {
        { "between Southshore and Tarren Mill", 0, 20, 32,
            { -853.2f, -533.5f, 10.0f, 0.24f }, { -34.1f, -923.4f, 54.6f, 0.15f }, 0.0f, 0.0f, 994258 },
        { "between Astranaar and Splintertree Post", 1, 20, 32,
            { 2676.2f, -422.9f, 107.1f, 0.65f }, { 2270.9f, -2538.2f, 93.9f, 0.06f }, 0.0f, 0.0f, 994258 },
        { "between Refuge Pointe and Hammerfall", 0, 30, 42,
            { -1246.6f, -2529.3f, 20.6f, 0.74f }, { -941.0f, -3526.7f, 70.9f, 3.49f }, 0.0f, 0.0f, 994259 },
        { "between the Rebel Camp and Grom'gol", 0, 33, 45,
            { -11322.4f, -202.5f, 75.6f, 0.43f }, { -12388.9f, 172.6f, 2.8f, 1.92f }, 0.0f, 0.0f, 994259 },
        // The south gate (game_tele GurubashiArena) and the north stands (where Short John Mithril stands).
        { "in the Gurubashi Arena", 0, 35, 60,
            { -13277.4f, 127.4f, 26.1f, 1.10f }, { -13184.5f, 332.7f, 40.3f, 4.40f }, -13202.9f, 276.8f, 994260 },
    };

    struct Settings
    {
        bool enabled = true;
        uint32 countdownMinutes = 5;
        uint32 openMinutes = 20;
        uint32 botsPerSide = 10;
        uint32 botsOpenAfter = 60;  // seconds; the players' head start at the open chest
        bool botsOpen = true;
        bool autoStart = false;
        uint32 intervalMin = 120;
        uint32 intervalMax = 240;
    };

    Settings settings;

    // The chest now, and who opened it: written by the loot hook on a map thread, read by the world thread.
    std::mutex g_chestLock;
    ObjectGuid g_chest;
    ObjectGuid g_opener;
    std::atomic<bool> g_anyChest{ false };

    bool IsHumanPlayer(Player* player)
    {
        return player && player->IsInWorld() && !GET_PLAYERBOT_AI(player) && !player->IsGameMaster() &&
               player->GetSession() && !player->GetSession()->IsBot() && !CoaWorld::IsTestDriver(player);
    }

    // Every real player online: the chest is news for the whole realm.
    void TellAll(char const* situation, Slots const& slots, std::string const& text)
    {
        for (auto const& [guid, player] : ObjectAccessor::GetPlayers())
            if (IsHumanPlayer(player))
            {
                std::string const line = WorldLine(player, situation, slots, text);
                ChatHandler handler(player->GetSession());
                handler.SendSysMessage("|cffff8000[Living World]|r " + line);
                handler.SendNotification(line);
            }
    }

    char const* SideName(TeamId team) { return team == TEAM_ALLIANCE ? "Alliance" : "Horde"; }

    std::string SpotLine(uint32 index)
    {
        Spot const& spot = SPOTS[index];
        return Acore::StringFormat("{}: {} (levels {} to {})", index + 1, spot.name, uint32(spot.minLevel),
            uint32(spot.maxLevel));
    }

    class ChestManager
    {
    public:
        static ChestManager& Instance()
        {
            static ChestManager instance;
            return instance;
        }

        bool Active() const { return _spot != nullptr; }

        void Update(uint32 diff)
        {
            _tick += diff;
            if (_tick < TICK_MS)
                return;
            _tick = 0;
            int64 const now = int64(time(nullptr));

            if (!_spot)
            {
                if (!_nextAuto)
                    RescheduleAuto(now);
                if (settings.enabled && settings.autoStart && now >= _nextAuto)
                {
                    std::string why;
                    if (!Start(nullptr, true, &why))
                        _nextAuto = now + 10 * MINUTE;
                }
                _lastTick = now;
                return;
            }

            Tick(now);
            _lastTick = now;
        }

        // index: a spot of SPOTS, or nullptr for the one most real players online fit. needAudience: with no spot named
        // and nobody of any spot's level online, nothing starts (the timer); a GM's start picks a spot anyway.
        bool Start(Spot const* only, bool needAudience, std::string* why)
        {
            if (_spot)
            {
                if (why)
                    *why = "A contested chest is already out " + std::string(_spot->name) + ". Only one at a time.";
                return false;
            }

            Spot const* spot = only ? only : PickSpot(needAudience);
            if (!spot)
            {
                if (why)
                    *why = "No real player online is of the level of a spot.";
                return false;
            }

            Map* map = sMapMgr->CreateBaseMap(spot->mapId);
            Position at;
            if (!map || !ChestGround(map, *spot, at))
            {
                if (why)
                    *why = Acore::StringFormat("No open ground was found {} for the chest.", spot->name);
                return false;
            }

            map->LoadGridsInRange(at, 60.0f);
            int64 const now = int64(time(nullptr));
            Times const times = Schedule(now, settings.countdownMinutes, settings.openMinutes);
            uint32 const lifetime = uint32(times.endsAt - now) + 2 * MINUTE;
            GameObject* go = map->SummonGameObject(spot->chestEntry, at.GetPositionX(), at.GetPositionY(),
                at.GetPositionZ(), at.GetOrientation(), 0.0f, 0.0f, 0.0f, 0.0f, lifetime);
            if (!go)
            {
                if (why)
                    *why = Acore::StringFormat("The chest (gameobject {}) could not be placed. Is its SQL applied?",
                        spot->chestEntry);
                return false;
            }
            // Shut until the countdown ends; kept loaded with nobody near; opened once, then gone.
            go->SetSpawnedByDefault(false);
            go->setActive(true);
            if (times.opensAt > now)
                go->SetGameObjectFlag(GO_FLAG_NOT_SELECTABLE);

            {
                std::lock_guard<std::mutex> lock(g_chestLock);
                g_chest = go->GetGUID();
                g_opener.Clear();
            }
            g_anyChest.store(true, std::memory_order_release);

            _spot = spot;
            _times = times;
            _chestPos = at;
            _unlocked = times.opensAt <= now;
            _lastTick = now;
            _lastBotTry = 0;
            _winner.clear();
            _winnerSide.clear();

            uint32 const bots = SendBots();
            std::string const minutes = std::to_string(settings.countdownMinutes);
            std::string const text = _unlocked
                ? Acore::StringFormat("A war chest has appeared {}, and it can be opened now! Opening it takes 8 seconds, "
                    "and a single hit stops it.", spot->name)
                : Acore::StringFormat("A war chest has appeared {}! It can be opened in {} minutes, and both sides are "
                    "sending their fighters.", spot->name, minutes);
            TellAll("sys_chest_start", { { "place", spot->name }, { "minutes", minutes } }, text);
            LOG_INFO("playerbots.coa", "CoA World: contested chest {} ({} bots, opens in {} min)", spot->name, bots,
                settings.countdownMinutes);
            LogEvent("chest", "", Acore::StringFormat("contested chest {} ({} bots)", spot->name, bots));
            return true;
        }

        // A GM's stop: the chest goes (unless it was opened: its loot is the winner's), the bots go home.
        void Stop()
        {
            if (_spot)
                End(true);
        }

        std::string Status() const
        {
            if (!_spot)
            {
                std::string out = "No contested chest.";
                if (!settings.enabled)
                    out += " (switched off)";
                else if (settings.autoStart && _nextAuto)
                    out += " Next one by the timer in about " + Clock(_nextAuto - int64(time(nullptr))) + ".";
                else
                    out += " (timer off)";
                return out;
            }

            int64 const now = int64(time(nullptr));
            std::string const where = Acore::StringFormat("Contested chest: spot {} ({}), ", SpotIndex() + 1,
                _spot->name);
            std::string const bots = Acore::StringFormat("{} bots.", BorrowedCount(BOT_OWNER_PVP_CHEST));
            switch (PhaseAt(_times, now))
            {
                case Phase::Countdown:
                    return where + "opens in " + Clock(_times.opensAt - now) + ", " + bots;
                case Phase::Open:
                    return where + "open, " + Clock(_times.endsAt - now) + " left, " + bots;
                case Phase::Won:
                case Phase::Over:
                    if (!_winner.empty())
                        return where + "opened by " + _winner + " (" + _winnerSide + "), the bots go home in " +
                               Clock(_times.wonAt + StaySeconds - now) + ".";
                    return where + "ending, " + bots;
                default:
                    return where + bots;
            }
        }

    private:
        uint32 SpotIndex() const { return uint32(_spot - SPOTS.data()); }

        void RescheduleAuto(int64 now)
        {
            _nextAuto = now + int64(NextAutoMinutes(settings.intervalMin, settings.intervalMax, urand(0, 1000))) * MINUTE;
        }

        void Tick(int64 now)
        {
            GameObject* go = Chest();
            ObjectGuid opener;
            {
                std::lock_guard<std::mutex> lock(g_chestLock);
                opener = g_opener;
            }

            if (!opener.IsEmpty() && !_times.wonAt)
                Won(opener, now);

            switch (PhaseAt(_times, now))
            {
                case Phase::Countdown:
                    if (!go)
                        return Gone();
                    if (OneMinuteWarning(_times, _lastTick, now))
                        TellAll("sys_chest_soon", { { "place", _spot->name } },
                            Acore::StringFormat("The war chest {} can be opened in one minute.", _spot->name));
                    break;
                case Phase::Open:
                    if (!go)
                        return Gone();
                    if (!_unlocked)
                    {
                        _unlocked = true;
                        go->RemoveGameObjectFlag(GO_FLAG_NOT_SELECTABLE);
                        TellAll("sys_chest_open", { { "place", _spot->name } },
                            Acore::StringFormat("The war chest {} can be opened now! Opening it takes 8 seconds, and a "
                                "single hit stops it.", _spot->name));
                    }
                    if (settings.botsOpen && BotsMayOpen(_times, now, settings.botsOpenAfter) &&
                        now - _lastBotTry >= BOT_TRY_SECONDS)
                    {
                        _lastBotTry = now;
                        BotsTryToOpen(go);
                    }
                    break;
                case Phase::Won:
                    break;
                case Phase::Over:
                    if (!_times.wonAt)
                        TellAll("sys_chest_unclaimed", { { "place", _spot->name } },
                            Acore::StringFormat("Nobody opened the war chest {} in time, and it has vanished.",
                                _spot->name));
                    End(!_times.wonAt);
                    break;
                default:
                    break;
            }
        }

        void Won(ObjectGuid opener, int64 now)
        {
            _times.wonAt = now;
            Player* winner = ObjectAccessor::FindConnectedPlayer(opener);
            _winner = winner ? winner->GetName() : std::string("someone");
            _winnerSide = winner ? SideName(winner->GetTeamId()) : std::string("unknown side");
            std::string const text = Acore::StringFormat("{} of the {} has opened the war chest {}!", _winner,
                _winnerSide, _spot->name);
            TellAll("sys_chest_won", { { "name", _winner }, { "side", _winnerSide }, { "place", _spot->name } }, text);
            LOG_INFO("playerbots.coa", "CoA World: contested chest {} opened by {} ({}{})", _spot->name, _winner,
                _winnerSide, winner && GET_PLAYERBOT_AI(winner) ? ", a bot" : "");
            LogEvent("chest", winner && GET_PLAYERBOT_AI(winner) ? _winner : "",
                Acore::StringFormat("{} ({}) opened the contested chest {}", _winner, _winnerSide, _spot->name));
        }

        // The chest is gone without being opened (despawned by hand, its map unloaded): the event ends quietly.
        void Gone()
        {
            LOG_INFO("playerbots.coa", "CoA World: contested chest {} is gone", _spot->name);
            End(false);
        }

        void End(bool despawn)
        {
            if (despawn && !_times.wonAt)
                if (GameObject* go = Chest())
                    go->DespawnOrUnsummon();
            g_anyChest.store(false, std::memory_order_release);
            {
                std::lock_guard<std::mutex> lock(g_chestLock);
                g_chest.Clear();
                g_opener.Clear();
            }
            ReleaseBots(BOT_OWNER_PVP_CHEST, true);
            LOG_INFO("playerbots.coa", "CoA World: contested chest {} ended", _spot->name);
            _spot = nullptr;
            _times = Times();
            RescheduleAuto(int64(time(nullptr)));
        }

        GameObject* Chest() const
        {
            ObjectGuid guid;
            {
                std::lock_guard<std::mutex> lock(g_chestLock);
                guid = g_chest;
            }
            Map* map = sMapMgr->FindBaseMap(_spot->mapId);
            GameObject* go = map && !guid.IsEmpty() ? map->GetGameObject(guid) : nullptr;
            return go && go->isSpawned() ? go : nullptr;
        }

        // The spot most real players online fit, ties at random. needAudience off: a random spot when nobody fits.
        static Spot const* PickSpot(bool needAudience)
        {
            std::vector<Spot const*> order;
            for (Spot const& spot : SPOTS)
                order.push_back(&spot);
            std::shuffle(order.begin(), order.end(), std::mt19937(urand(0, 0x7FFFFFFF)));

            Spot const* best = nullptr;
            uint32 bestCount = 0;
            for (Spot const* spot : order)
            {
                uint32 count = 0;
                for (auto const& [guid, player] : ObjectAccessor::GetPlayers())
                    if (IsHumanPlayer(player) && player->GetLevel() >= spot->minLevel &&
                        player->GetLevel() <= spot->maxLevel + 5)
                        ++count;
                if (count > bestCount)
                {
                    best = spot;
                    bestCount = count;
                }
            }
            if (!best && !needAudience)
                best = order.front();
            return best;
        }

        // The chest's place: the spot's own, or open ground near the middle of the two posts.
        static bool ChestGround(Map* map, Spot const& spot, Position& out)
        {
            if (spot.chestX || spot.chestY)
            {
                float const z = map->GetHeight(spot.chestX, spot.chestY, 60.0f, true, 100.0f);
                if (z <= INVALID_HEIGHT)
                    return false;
                out = Position(spot.chestX, spot.chestY, z, 0.0f);
                return true;
            }
            for (float t : { 0.5f, 0.45f, 0.55f, 0.4f, 0.6f, 0.35f, 0.65f })
            {
                float const x = spot.alliancePost.GetPositionX() +
                                t * (spot.hordePost.GetPositionX() - spot.alliancePost.GetPositionX());
                float const y = spot.alliancePost.GetPositionY() +
                                t * (spot.hordePost.GetPositionY() - spot.alliancePost.GetPositionY());
                float const z = map->GetHeight(x, y, MAX_HEIGHT, false);
                if (z <= INVALID_HEIGHT || map->IsInWater(PHASEMASK_NORMAL, x, y, z, 2.0f))
                    continue;
                out = Position(x, y, z, 0.0f);
                return true;
            }
            return false;
        }

        // Both sides: the packs out on that continent, then BotsPerSide fighters each.
        uint32 SendBots()
        {
            uint32 const packs = SendPvpPacksTo(_spot->mapId, _chestPos, _spot->minLevel, _spot->maxLevel);
            uint32 got = 0;
            for (TeamId team : { TEAM_ALLIANCE, TEAM_HORDE })
            {
                BorrowRequest request;
                request.mapId = _spot->mapId;
                request.goal = _chestPos;
                request.rally = team == TEAM_ALLIANCE ? _spot->alliancePost : _spot->hordePost;
                request.team = team;
                request.minLevel = _spot->minLevel;
                request.maxLevel = _spot->maxLevel;
                request.count = settings.botsPerSide;
                request.nearRadius = 400.0f;
                request.teleport = true;
                got += BorrowPvpFighters(BOT_OWNER_PVP_CHEST, request);
            }
            for (ObjectGuid const& guid : BorrowedBots(BOT_OWNER_PVP_CHEST))
                if (Player* bot = ObjectAccessor::FindPlayer(guid))
                    if (bot->IsInWorld())
                        bot->UpdatePvP(true, true);
            if (packs)
                LOG_INFO("playerbots.coa", "CoA World: {} PvP pack(s) head for the contested chest", packs);
            return got;
        }

        // One of the bots near the chest and out of combat goes to it and starts the cast. Nothing while a bot is
        // already at it.
        void BotsTryToOpen(GameObject* go)
        {
            std::vector<Player*> nearby;
            for (ObjectGuid const& guid : BorrowedBots(BOT_OWNER_PVP_CHEST))
            {
                Player* bot = ObjectAccessor::FindPlayer(guid);
                if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->GetMap() != go->GetMap())
                    continue;
                if (Spell const* spell = bot->GetCurrentSpell(CURRENT_GENERIC_SPELL))
                    if (spell->GetSpellInfo() && spell->GetSpellInfo()->Id == OPENING_SPELL)
                        return;
                if (!bot->IsInCombat() && bot->IsWithinDistInMap(go, 40.0f))
                    nearby.push_back(bot);
            }
            if (nearby.empty())
                return;

            std::sort(nearby.begin(), nearby.end(),
                [go](Player* a, Player* b) { return a->GetExactDist2dSq(go) < b->GetExactDist2dSq(go); });
            Player* bot = nearby.front();
            if (bot->IsWithinDistInMap(go, OPEN_REACH))
            {
                bot->StopMoving();
                bot->SetFacingToObject(go);
                bot->CastSpell(go, OPENING_SPELL, false);
            }
            else
                bot->GetMotionMaster()->MovePoint(0, go->GetPositionX(), go->GetPositionY(), go->GetPositionZ());
        }

        Spot const* _spot = nullptr;
        Times _times;
        Position _chestPos;
        bool _unlocked = false;
        int64 _lastTick = 0;
        int64 _lastBotTry = 0;
        int64 _nextAuto = 0;
        uint32 _tick = 0;
        std::string _winner;
        std::string _winnerSide;
    };

    ChestManager& Chests() { return ChestManager::Instance(); }

    void LoadSettings()
    {
        auto key = [](char const* name) { return std::string(PREFIX) + name; };
        settings.enabled = sConfigMgr->GetOption<bool>(key("Enable"), true, false);
        settings.countdownMinutes = std::min<uint32>(60, sConfigMgr->GetOption<uint32>(key("CountdownMinutes"), 5, false));
        settings.openMinutes = std::clamp<uint32>(sConfigMgr->GetOption<uint32>(key("OpenMinutes"), 20, false), 1, 120);
        settings.botsPerSide = std::min<uint32>(40, sConfigMgr->GetOption<uint32>(key("BotsPerSide"), 10, false));
        settings.botsOpen = sConfigMgr->GetOption<bool>(key("BotsOpen"), true, false);
        settings.botsOpenAfter = sConfigMgr->GetOption<uint32>(key("BotsOpenAfterSeconds"), 60, false);
        settings.autoStart = sConfigMgr->GetOption<bool>(key("Auto.Enable"), false, false);
        settings.intervalMin = sConfigMgr->GetOption<uint32>(key("Auto.IntervalMin"), 120, false);
        settings.intervalMax = sConfigMgr->GetOption<uint32>(key("Auto.IntervalMax"), 240, false);
    }
}

// Map threads: the chest's loot opens for someone (the end of the "Opening" cast, or a GM's use). The first one wins.
class CoaWorldChestGameObjectScript : public AllGameObjectScript
{
public:
    CoaWorldChestGameObjectScript() : AllGameObjectScript("CoaWorldChestGameObjectScript") { }

    void OnGameObjectLootStateChanged(GameObject* go, uint32 state, Unit* unit) override
    {
        if (state != GO_ACTIVATED || !unit || !go || !g_anyChest.load(std::memory_order_acquire))
            return;
        std::lock_guard<std::mutex> lock(g_chestLock);
        if (go->GetGUID() == g_chest && g_opener.IsEmpty() && unit->IsPlayer())
            g_opener = unit->GetGUID();
    }
};

class CoaWorldChestWorldScript : public WorldScript
{
public:
    CoaWorldChestWorldScript()
        : WorldScript("CoaWorldChestWorldScript", { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE })
    {
    }

    void OnAfterConfigLoad(bool reload) override
    {
        if (reload)
            LoadSettings();
    }

    void OnStartup() override { LoadSettings(); }

    void OnUpdate(uint32 diff) override
    {
        if (settings.enabled || Chests().Active())
            Chests().Update(diff);
    }
};

class CoaWorldChestCommandScript : public CommandScript
{
public:
    CoaWorldChestCommandScript() : CommandScript("CoaWorldChestCommandScript") { }

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable chestTable = {
            { "list",   HandleList,   SEC_GAMEMASTER, Console::Yes },
            { "start",  HandleStart,  SEC_GAMEMASTER, Console::Yes },
            { "stop",   HandleStop,   SEC_GAMEMASTER, Console::Yes },
            { "status", HandleStatus, SEC_GAMEMASTER, Console::Yes },
        };
        static ChatCommandTable worldTable = {
            { "chest", chestTable },
        };
        static ChatCommandTable commandTable = {
            { "coaworld", worldTable },
        };
        return commandTable;
    }

    // One line per spot, "<n>: <where> (levels <min> to <max>)", for the GmPanel.
    static bool HandleList(ChatHandler* handler)
    {
        for (uint32 i = 0; i < SPOTS.size(); ++i)
            handler->SendSysMessage(SpotLine(i));
        return true;
    }

    // .coaworld chest start [spot]
    static bool HandleStart(ChatHandler* handler, Optional<uint32> spot)
    {
        Spot const* only = nullptr;
        if (spot)
        {
            if (!*spot || *spot > SPOTS.size())
            {
                handler->SendSysMessage("No such spot. See .coaworld chest list.");
                handler->SetSentErrorMessage(true);
                return false;
            }
            only = &SPOTS[*spot - 1];
        }
        std::string why;
        if (!settings.enabled)
            why = "The contested chest is switched off (AiPlayerbot.CoaWorld.ContestedChest.Enable = 0).";
        if (!settings.enabled || !Chests().Start(only, false, &why))
        {
            handler->SendSysMessage("No chest started. " + why);
            handler->SetSentErrorMessage(true);
            return false;
        }
        handler->SendSysMessage(Chests().Status());
        return true;
    }

    static bool HandleStop(ChatHandler* handler)
    {
        Chests().Stop();
        handler->SendSysMessage(Chests().Status());
        return true;
    }

    static bool HandleStatus(ChatHandler* handler)
    {
        handler->SendSysMessage(Chests().Status());
        return true;
    }
};

void AddSC_coa_world_chest()
{
    new CoaWorldChestGameObjectScript();
    new CoaWorldChestWorldScript();
    new CoaWorldChestCommandScript();
}
