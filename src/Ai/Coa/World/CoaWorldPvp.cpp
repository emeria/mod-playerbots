/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

/*
 * CoA World: world PvP and the defence of the capitals.
 *
 * Skirmishes: now and then, the posts of a contested zone send their fighters at each other
 * (Southshore and Tarren Mill, Astranaar and Splintertree, Refuge Pointe and Hammerfall, the Rebel
 * Camp and Grom'gol). Random bots of both sides, of the zone's level and under a PvP ruleset of CoA
 * (the only ones a bot starts a fight with), leave their post (brought there out of sight if they
 * were far) and walk to the middle ground, where they meet. The real players of that level are told.
 *
 * Capital defence: when enough real players of the other side are inside a capital, random bots of
 * the capital's side and of the attackers' level rally inside the city (out of sight) and go for the
 * attackers, following them as they move; the city's side is told. They stand down when the city
 * has been clear for two minutes.
 *
 * PvP guilds (CoA home, emeria/coa-home-server#185): the members of a guild with the theme "pvp" are borrowed
 * first for a skirmish and for the defence of a capital. A PvP guild named in WorldPvp.Packs.Guilds with a pack
 * size also sends its free members out in packs of that size: they gather at a contested zone of their level (or
 * around one of them when no zone fits), flagged for PvP. A pack is one party (a raid above five) led by one of its
 * members, whom the others follow (#198): the leader queues the party for a battleground, and the party is kept
 * until the pack breaks up, which it never does in a battleground or its queue.
 *
 * Written for CoA from the behaviour wanted in the 3.0 plan (skirmish hot spots, reactive defence of
 * the capitals); no code taken from any other project. Coordinates: CoA game_tele. World thread only.
 * Config: AiPlayerbot.CoaWorld.WorldPvp.*, off by default.
 */

#include "CoaWorldPvp.h"

#include "CoaPermanent.h"
#include "CoaPvpPackRules.h"
#include "Chat.h"
#include "ChatCommand.h"
#include "Config.h"
#include "Group.h"
#include "GroupMgr.h"
#include "Guild.h"
#include "GuildMgr.h"
#include "Log.h"
#include "Map.h"
#include "MapMgr.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"
#include "RandomPlayerbotMgr.h"
#include "ScriptMgr.h"
#include "StringFormat.h"
#include "WorldSession.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <unordered_set>
#include <vector>

using namespace Acore::ChatCommands;

namespace
{
    using namespace CoaWorld;

    constexpr char const* PREFIX = "AiPlayerbot.CoaWorld.WorldPvp.";
    constexpr uint32 MINUTE_MS = MINUTE * IN_MILLISECONDS;
    constexpr uint32 CHECK_MS = 30 * IN_MILLISECONDS;
    constexpr uint32 PACK_CHECK_MS = 60 * IN_MILLISECONDS;
    constexpr uint32 PACK_SLOTS = 100;

    struct Front
    {
        char const* name;        // for the message
        uint32 mapId;
        uint8 minLevel;
        uint8 maxLevel;
        Position alliancePost;
        Position hordePost;
    };

    std::vector<Front> const FRONTS = {
        { "between Southshore and Tarren Mill", 0, 20, 32,
            { -853.2f, -533.5f, 10.0f, 0.24f }, { -34.1f, -923.4f, 54.6f, 0.15f } },
        { "between Astranaar and Splintertree Post", 1, 20, 32,
            { 2676.2f, -422.9f, 107.1f, 0.65f }, { 2270.9f, -2538.2f, 93.9f, 0.06f } },
        { "between Refuge Pointe and Hammerfall", 0, 30, 42,
            { -1246.6f, -2529.3f, 20.6f, 0.74f }, { -941.0f, -3526.7f, 70.9f, 3.49f } },
        { "between the Rebel Camp and Grom'gol", 0, 33, 45,
            { -11322.4f, -202.5f, 75.6f, 0.43f }, { -12388.9f, 172.6f, 2.8f, 1.92f } },
    };

    struct Capital
    {
        char const* name;
        uint32 zoneId;
        uint32 mapId;
        TeamId team;
        Position rally;
    };

    std::vector<Capital> const CAPITALS = {
        { "Stormwind", 1519, 0, TEAM_ALLIANCE, { -8833.4f, 628.6f, 94.0f, 1.07f } },
        { "Ironforge", 1537, 0, TEAM_ALLIANCE, { -4918.9f, -940.4f, 501.6f, 5.42f } },
        { "Darnassus", 1657, 1, TEAM_ALLIANCE, { 9949.6f, 2284.2f, 1341.4f, 1.60f } },
        { "Orgrimmar", 1637, 1, TEAM_HORDE, { 1629.9f, -4373.6f, 31.6f, 3.70f } },
        { "Undercity", 1497, 0, TEAM_HORDE, { 1584.1f, 240.3f, -52.2f, 0.04f } },
        { "Thunder Bluff", 1638, 1, TEAM_HORDE, { -1277.4f, 124.8f, 131.3f, 5.22f } },
    };

    struct Settings
    {
        bool enabled = false;
        bool skirmishEnabled = true;
        uint32 skirmishIntervalMin = 45;
        uint32 skirmishIntervalMax = 90;
        uint32 skirmishDuration = 20;
        uint32 skirmishBotsPerSide = 8;
        bool defenceEnabled = true;
        uint32 defenceMinAttackers = 3;
        uint32 defenceDefendersPerAttacker = 4;
        uint32 defenceMaxDefenders = 40;
        uint32 defenceCooldown = 10;
        uint32 botsLevelRange = 5;
        // #185: packs of a PvP guild's members.
        bool packsEnabled = true;
        std::vector<std::pair<std::string, CoaPvpPack::Range>> packs;  // by guild name; empty: no guild forms packs
        uint32 packsPerGuild = 2;
        uint32 packMinutes = 30;
    };

    Settings settings;

    // #185. World thread only, like everything here: set just before a borrow, read by its filter.
    std::vector<uint32> g_pvpGuilds;  // the guilds with the PvP theme
    uint32 g_packGuild = 0;           // the guild a pack is being gathered for

    void RefreshPvpGuilds() { g_pvpGuilds = CoaPermanent::GuildsOf(CoaPermanentRules::Theme::Pvp); }

    bool InPvpGuild(Player* bot)
    {
        uint32 const guild = bot->GetGuildId();
        return guild && std::find(g_pvpGuilds.begin(), g_pvpGuilds.end(), guild) != g_pvpGuilds.end();
    }

    // A skirmish takes bots under a PvP ruleset only; those of a PvP guild go first.
    bool PvpGuildFighter(Player* bot) { return CoaWorld::HasPvpRuleset(bot) && InPvpGuild(bot); }

    bool PackMember(Player* bot) { return g_packGuild && bot->GetGuildId() == g_packGuild; }

    // #198: the bots in a pack now, for CoaWorldInPvpPack. Written by the world thread, read from the map threads.
    std::mutex g_packBotsLock;
    std::unordered_set<ObjectGuid> g_packBots;
    std::atomic<bool> g_anyPackBot{ false };

    // The party a pack's member is in. In a battleground the core puts it in the battleground's raid and keeps its
    // own party aside: that one.
    Group* PartyOf(Player* bot)
    {
        return bot->GetOriginalGroup() ? bot->GetOriginalGroup() : bot->GetGroup();
    }

    // The pack sizes of a guild, from the setting. max 0: it forms no packs.
    CoaPvpPack::Range PackRangeOf(uint32 guildId)
    {
        if (settings.packs.empty())
            return {};
        Guild* guild = sGuildMgr->GetGuildById(guildId);
        return guild ? CoaPvpPack::RangeOf(settings.packs, guild->GetName()) : CoaPvpPack::Range{};
    }

    bool IsHumanPlayer(Player* player)
    {
        return player && player->IsInWorld() && !GET_PLAYERBOT_AI(player) && !player->IsGameMaster() &&
               player->GetSession() && !player->GetSession()->IsBot() && !CoaWorld::IsTestDriver(player);
    }

    void Tell(Player* player, std::string const& text)
    {
        ChatHandler handler(player->GetSession());
        handler.SendSysMessage("|cffff8000[Living World]|r " + text);
        handler.SendNotification(text);
    }

    // The fronts as the skirmish command names them: "1 between Southshore and Tarren Mill (levels 20 to 32); 2 ...".
    std::string FrontList()
    {
        std::string out;
        for (size_t i = 0; i < FRONTS.size(); ++i)
            out += Acore::StringFormat("{}{} {} (levels {} to {})", i ? "; " : "", i + 1, FRONTS[i].name,
                uint32(FRONTS[i].minLevel), uint32(FRONTS[i].maxLevel));
        return out;
    }

    class PvpManager
    {
    public:
        static PvpManager& Instance()
        {
            static PvpManager instance;
            return instance;
        }

        bool Busy() const { return _skirmish.active || !_defences.empty() || !_packs.empty(); }

        void Update(uint32 diff)
        {
            if (!_scheduled)
            {
                _scheduled = true;
                RescheduleSkirmish();
            }

            _skirmishTimer -= diff;
            if (_skirmishTimer <= 0)
            {
                if (_skirmish.active)
                    EndSkirmish();
                else if (!settings.enabled || !settings.skirmishEnabled || !StartSkirmish(nullptr))
                    _skirmishTimer = int64(5) * MINUTE_MS;
            }

            _packTimer += diff;
            if (_packTimer >= PACK_CHECK_MS)
            {
                _packTimer = 0;
                UpdatePacks();
            }

            _checkTimer += diff;
            if (_checkTimer < CHECK_MS)
                return;
            _checkTimer = 0;
            UpdateDefences();
        }

        // why: when no skirmish starts, the reason in words for the one who asked (the command).
        bool StartSkirmish(Front const* only, std::string* why = nullptr)
        {
            if (_skirmish.active)
            {
                if (why)
                    *why = Acore::StringFormat("A skirmish is already running {} ({} bots, about {} minutes left). "
                        "Only one runs at a time.", _skirmish.front->name, BorrowedCount(BOT_OWNER_PVP_SKIRMISH),
                        std::max<int64>(1, _skirmishTimer / MINUTE_MS));
                return false;
            }

            // A front of the level of the real players online, preferring the one most of them fit.
            Front const* best = only;
            if (!best)
            {
                uint32 bestCount = 0;
                std::vector<Front const*> order;
                for (Front const& f : FRONTS)
                    order.push_back(&f);
                std::shuffle(order.begin(), order.end(), std::mt19937(urand(0, 0x7FFFFFFF)));
                for (Front const* f : order)
                {
                    uint32 count = uint32(Audience(*f).size());
                    if (count > bestCount)
                    {
                        best = f;
                        bestCount = count;
                    }
                }
                if (!best)
                {
                    if (why)
                        *why = "No front fits: a skirmish started without a front needs a real player of that front's "
                               "level online, and a character in GM mode doesn't count. Name a front to start one "
                               "anyway: " + FrontList();
                    return false;
                }
            }

            Map* map = sMapMgr->CreateBaseMap(best->mapId);
            Position middle;
            if (!map || !MiddleGround(map, *best, middle))
            {
                if (why)
                    *why = Acore::StringFormat("No open ground was found {} for the two sides to meet.", best->name);
                return false;
            }

            _skirmish.active = true;
            _skirmish.front = best;
            _skirmish.middle = middle;
            _skirmishTimer = int64(std::max<uint32>(1, settings.skirmishDuration)) * MINUTE_MS;

            uint32 got = 0;
            for (TeamId team : { TEAM_ALLIANCE, TEAM_HORDE })
            {
                BorrowRequest request;
                request.mapId = best->mapId;
                request.goal = middle;
                request.rally = team == TEAM_ALLIANCE ? best->alliancePost : best->hordePost;
                request.team = team;
                request.minLevel = best->minLevel;
                request.maxLevel = best->maxLevel;
                request.count = settings.skirmishBotsPerSide;
                request.nearRadius = 400.0f;
                request.teleport = true;
                got += BorrowPvpFighters(BOT_OWNER_PVP_SKIRMISH, request);
            }

            if (got)
                for (Player* bot : Borrowed(BOT_OWNER_PVP_SKIRMISH))
                    bot->UpdatePvP(true, true);

            std::string text = Acore::StringFormat("Fighting has broken out {}! The posts are sending their fighters.",
                best->name);
            for (Player* player : Audience(*best))
                Tell(player, WorldLine(player, "sys_skirmish", { { "place", best->name } }, text));
            BorrowedSay(BOT_OWNER_PVP_SKIRMISH, 0, "pvp_skirmish", { { "place", best->name } }, 2);

            LOG_INFO("playerbots.coa", "CoA World: skirmish {} ({} bots)", best->name, got);
            return true;
        }

        void EndSkirmish()
        {
            ReleaseBots(BOT_OWNER_PVP_SKIRMISH, true);
            _skirmish.active = false;
            RescheduleSkirmish();
        }

        void StopAll()
        {
            if (_skirmish.active)
                EndSkirmish();
            for (Defence const& d : _defences)
                ReleaseBots(d.Owner(), true);
            _defences.clear();
            for (Pack const& pack : _packs)
                BreakUp(pack);
            _packs.clear();
            PublishPackBots();
        }

        std::string Status() const
        {
            std::string out = _skirmish.active ? Acore::StringFormat("Skirmish {} ({} bots).", _skirmish.front->name,
                BorrowedCount(BOT_OWNER_PVP_SKIRMISH)) : std::string("No skirmish.");
            for (Defence const& d : _defences)
                out += Acore::StringFormat(" {} defended by {} bots.", d.capital->name, BorrowedCount(d.Owner()));
            for (Pack const& pack : _packs)
            {
                Guild* guild = sGuildMgr->GetGuildById(pack.guildId);
                out += Acore::StringFormat(" A pack of {} ({} bots).", guild ? guild->GetName() : std::string("a guild"),
                    BorrowedCount(pack.owner));
            }
            if (!settings.enabled)
                out += " (switched off)";
            return out;
        }

        // #258: the packs of the levels wanted on that map head for goal; their leader goes, the others follow it.
        uint32 SendPacksTo(uint32 mapId, Position const& goal, uint32 minLevel, uint32 maxLevel)
        {
            uint32 sent = 0;
            WorldPosition const worldGoal(mapId, goal.GetPositionX(), goal.GetPositionY(), goal.GetPositionZ());
            for (Pack& pack : _packs)
            {
                std::vector<Player*> const members = Borrowed(pack.owner);
                if (members.empty() || InBattle(Connected(pack.owner)))
                    continue;
                Player* leader = members.front();
                if (Group* const party = leader->GetGroup())
                    for (Player* bot : members)
                        if (bot->GetGUID() == party->GetLeaderGUID())
                            leader = bot;
                if (leader->GetMapId() != mapId || leader->GetLevel() < minLevel || leader->GetLevel() > maxLevel)
                    continue;
                PlayerbotAI* leaderAI = GET_PLAYERBOT_AI(leader);
                if (!leaderAI)
                    continue;
                leaderAI->rpgInfo.ChangeToGoGrind(worldGoal);
                pack.mapId = mapId;
                pack.goal = goal;
                ++sent;
            }
            return sent;
        }

    private:
        struct Skirmish
        {
            bool active = false;
            Front const* front = nullptr;
            Position middle;
        };

        struct Defence
        {
            Capital const* capital = nullptr;
            uint32 index = 0;
            time_t clearSince = 0;   // 0 while attackers are inside
            uint32 Owner() const { return BOT_OWNER_PVP_DEFENCE_BASE + index; }
        };

        // #185: some members of a PvP guild out together.
        struct Pack
        {
            uint32 guildId = 0;
            uint32 owner = 0;
            uint32 mapId = 0;
            Position goal;
            time_t until = 0;
        };

        void RescheduleSkirmish()
        {
            uint32 low = std::max<uint32>(1, settings.skirmishIntervalMin);
            uint32 high = std::max(low, settings.skirmishIntervalMax);
            _skirmishTimer = int64(urand(low, high)) * MINUTE_MS;
        }

        static std::vector<Player*> Borrowed(uint32 owner)
        {
            std::vector<Player*> out;
            for (ObjectGuid const& guid : BorrowedBots(owner))
                if (Player* bot = ObjectAccessor::FindPlayer(guid))
                    if (bot->IsInWorld())
                        out.push_back(bot);
            return out;
        }

        // The defenders already in the city follow the attackers.
        static void RetargetDefenders(uint32 owner, WorldPosition const& goal)
        {
            for (Player* bot : Borrowed(owner))
                if (PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot))
                    if (!bot->IsInCombat() && bot->GetMapId() == goal.GetMapId())
                        botAI->rpgInfo.ChangeToGoGrind(goal);
        }

        // A spot of open ground near the middle of the two posts.
        static bool MiddleGround(Map* map, Front const& front, Position& out)
        {
            for (float t : { 0.5f, 0.45f, 0.55f, 0.4f, 0.6f, 0.35f, 0.65f })
            {
                float x = front.alliancePost.GetPositionX() + t * (front.hordePost.GetPositionX() - front.alliancePost.GetPositionX());
                float y = front.alliancePost.GetPositionY() + t * (front.hordePost.GetPositionY() - front.alliancePost.GetPositionY());
                float z = map->GetHeight(x, y, MAX_HEIGHT, false);
                if (z <= INVALID_HEIGHT || map->IsInWater(PHASEMASK_NORMAL, x, y, z, 2.0f))
                    continue;
                out = Position(x, y, z + 0.5f, 0.0f);
                return true;
            }
            return false;
        }

        // Real players of the front's level, both sides.
        static std::vector<Player*> Audience(Front const& front)
        {
            std::vector<Player*> out;
            for (auto const& [guid, player] : ObjectAccessor::GetPlayers())
                if (IsHumanPlayer(player) && player->GetLevel() >= front.minLevel && player->GetLevel() <= front.maxLevel + 5)
                    out.push_back(player);
            return out;
        }

        void UpdateDefences()
        {
            time_t now = time(nullptr);
            for (uint32 i = 0; i < CAPITALS.size(); ++i)
            {
                Capital const& capital = CAPITALS[i];
                std::vector<Player*> attackers;
                for (auto const& [guid, player] : ObjectAccessor::GetPlayers())
                    if (IsHumanPlayer(player) && player->IsAlive() && player->GetZoneId() == capital.zoneId &&
                        player->GetTeamId() != capital.team)
                        attackers.push_back(player);

                auto itr = std::find_if(_defences.begin(), _defences.end(),
                    [&capital](Defence const& d) { return d.capital == &capital; });

                if (itr == _defences.end())
                {
                    if (!settings.enabled || !settings.defenceEnabled ||
                        attackers.size() < std::max<uint32>(1, settings.defenceMinAttackers) ||
                        _cooldown[i] > now)
                        continue;
                    Defence d;
                    d.capital = &capital;
                    d.index = i;
                    _defences.push_back(d);
                    Rally(_defences.back(), attackers, true);
                    continue;
                }

                if (attackers.empty())
                {
                    if (!itr->clearSince)
                        itr->clearSince = now;
                    else if (now - itr->clearSince >= 2 * MINUTE)
                    {
                        ReleaseBots(itr->Owner(), true);
                        _cooldown[i] = now + settings.defenceCooldown * MINUTE;
                        LOG_INFO("playerbots.coa", "CoA World: {} defenders stand down", capital.name);
                        _defences.erase(itr);
                    }
                    continue;
                }

                itr->clearSince = 0;
                Rally(*itr, attackers, false);
            }
        }

        // More defenders while the attackers grow, all heading for one of them.
        void Rally(Defence& defence, std::vector<Player*> const& attackers, bool first)
        {
            Capital const& capital = *defence.capital;
            Player* target = attackers[urand(0, attackers.size() - 1)];

            std::vector<uint8> levels;
            for (Player* p : attackers)
                levels.push_back(p->GetLevel());
            std::nth_element(levels.begin(), levels.begin() + levels.size() / 2, levels.end());
            uint32 level = levels[levels.size() / 2];

            uint32 want = std::min<uint32>(settings.defenceMaxDefenders,
                uint32(attackers.size()) * settings.defenceDefendersPerAttacker);
            uint32 have = BorrowedCount(defence.Owner());

            // Those already there follow the attackers.
            Position goal = target->GetPosition();
            WorldPosition worldGoal(capital.mapId, goal.GetPositionX(), goal.GetPositionY(), goal.GetPositionZ());
            if (have < want)
            {
                BorrowRequest request;
                request.mapId = capital.mapId;
                request.goal = goal;
                request.rally = capital.rally;
                request.team = capital.team;
                request.minLevel = uint32(std::max<int32>(10, int32(level) - int32(settings.botsLevelRange)));
                request.maxLevel = level + settings.botsLevelRange;
                request.count = want - have;
                request.nearRadius = 300.0f;
                request.teleport = true;
                // #185: the members of a PvP guild first, then any bot for the places left.
                uint32 fromGuilds = 0;
                RefreshPvpGuilds();
                if (!g_pvpGuilds.empty())
                {
                    request.filter = &InPvpGuild;
                    fromGuilds = BorrowBots(defence.Owner(), request);
                    request.filter = nullptr;
                }
                if (fromGuilds < want - have)
                {
                    request.count = want - have - fromGuilds;
                    BorrowBots(defence.Owner(), request);
                }
            }
            RetargetDefenders(defence.Owner(), worldGoal);

            if (first)
            {
                std::string text = Acore::StringFormat("{} is under attack! Its defenders are rallying.", capital.name);
                for (auto const& [guid, player] : ObjectAccessor::GetPlayers())
                    if (IsHumanPlayer(player) && player->GetTeamId() == capital.team)
                        Tell(player, WorldLine(player, "sys_capital", { { "city", capital.name } }, text));
                BorrowedSay(defence.Owner(), 0, "pvp_capital", { { "city", capital.name } }, 2);
                LOG_INFO("playerbots.coa", "CoA World: {} attacked by {} players, {} defenders", capital.name, attackers.size(),
                    BorrowedCount(defence.Owner()));
            }
        }

        // ---- #185: packs ----

        // Once a minute: a pack whose time is up or that fell under its guild's smallest size breaks up, the
        // others keep their party, and a guild short of packs gathers a new one.
        void UpdatePacks()
        {
            time_t const now = time(nullptr);
            bool const on = settings.enabled && settings.packsEnabled;
            for (auto itr = _packs.begin(); itr != _packs.end();)
            {
                CoaPvpPack::Range const range = PackRangeOf(itr->guildId);
                // Counted while on the way into a battleground or out of it too (not in the world for a moment).
                std::vector<Player*> const members = Connected(itr->owner);
                bool const inBattle = InBattle(members);
                if (!on || CoaPvpPack::TimeUp(now, itr->until, inBattle) ||
                    !CoaPvpPack::HoldsTogether(members.size(), range))
                {
                    BreakUp(*itr);
                    itr = _packs.erase(itr);
                    continue;
                }
                if (!inBattle)
                    KeepParty(Borrowed(itr->owner));
                ++itr;
            }

            if (on && !settings.packs.empty())
                for (uint32 guildId : CoaPermanent::GuildsOf(CoaPermanentRules::Theme::Pvp))
                {
                    CoaPvpPack::Range const range = PackRangeOf(guildId);
                    if (!range.max)
                        continue;
                    uint32 const running = uint32(std::count_if(_packs.begin(), _packs.end(),
                        [guildId](Pack const& pack) { return pack.guildId == guildId; }));
                    if (running < settings.packsPerGuild)
                        StartPack(guildId, range, now);
                }
            PublishPackBots();
        }

        // The bots of owner that are online, in the world or between two maps.
        static std::vector<Player*> Connected(uint32 owner)
        {
            std::vector<Player*> out;
            for (ObjectGuid const& guid : BorrowedBots(owner))
                if (Player* bot = ObjectAccessor::FindConnectedPlayer(guid))
                    out.push_back(bot);
            return out;
        }

        // A member is in a battleground or queued for one, or on its way between two maps: the party is left as it
        // is, and the pack does not break up for its time.
        static bool InBattle(std::vector<Player*> const& members)
        {
            return std::any_of(members.begin(), members.end(), [](Player* bot)
            {
                return bot->InBattleground() || bot->InBattlegroundQueue() || bot->IsBeingTeleported() ||
                       !bot->IsInWorld();
            });
        }

        void PublishPackBots() const
        {
            std::unordered_set<ObjectGuid> bots;
            for (Pack const& pack : _packs)
                for (ObjectGuid const& guid : BorrowedBots(pack.owner))
                    bots.insert(guid);
            std::lock_guard<std::mutex> lock(g_packBotsLock);
            g_packBots.swap(bots);
            g_anyPackBot.store(!g_packBots.empty(), std::memory_order_release);
        }

        // A borrow owner no pack uses, or 0.
        uint32 FreePackOwner() const
        {
            for (uint32 slot = 0; slot < PACK_SLOTS; ++slot)
            {
                uint32 const owner = BOT_OWNER_PVP_PACK_BASE + slot;
                if (std::none_of(_packs.begin(), _packs.end(), [owner](Pack const& pack) { return pack.owner == owner; }))
                    return owner;
            }
            return 0;
        }

        // Gathers a pack around one free member of the guild: at a contested zone of its level when there is
        // one, around the member itself otherwise. Too few members free: nothing happens until the next check.
        void StartPack(uint32 guildId, CoaPvpPack::Range const& range, time_t now)
        {
            uint32 const owner = FreePackOwner();
            if (!owner)
                return;

            std::vector<Player*> free;
            for (auto const& [guid, bot] : RandomBots())
                if (bot && bot->GetGuildId() == guildId && IsFreeBot(bot))
                    free.push_back(bot);
            if (!CoaPvpPack::HoldsTogether(free.size(), range))
                return;
            Player* seed = free[urand(0, uint32(free.size()) - 1)];

            BorrowRequest request;
            request.mapId = seed->GetMapId();
            request.goal = seed->GetPosition();
            request.rally = seed->GetPosition();
            std::vector<Front const*> fronts;
            for (Front const& front : FRONTS)
                if (seed->GetLevel() >= front.minLevel && seed->GetLevel() <= front.maxLevel)
                    fronts.push_back(&front);
            if (!fronts.empty())
            {
                Front const* front = fronts[urand(0, uint32(fronts.size()) - 1)];
                Position middle;
                Map* map = sMapMgr->CreateBaseMap(front->mapId);
                if (map && MiddleGround(map, *front, middle))
                {
                    request.mapId = front->mapId;
                    request.goal = middle;
                    request.rally = seed->GetTeamId() == TEAM_ALLIANCE ? front->alliancePost : front->hordePost;
                }
            }
            request.team = seed->GetTeamId();
            CoaPvpPack::Levels const levels = CoaPvpPack::PackLevels(seed->GetLevel(), settings.botsLevelRange);
            request.minLevel = levels.min;
            request.maxLevel = levels.max;
            request.count = CoaPvpPack::PackSize(range, urand(0, 1000));
            request.nearRadius = 400.0f;
            request.teleport = true;
            request.filter = &PackMember;

            g_packGuild = guildId;
            uint32 const got = BorrowBots(owner, request);
            g_packGuild = 0;
            if (!CoaPvpPack::HoldsTogether(got, range))
            {
                ReleaseBots(owner, true);
                return;
            }

            for (Player* bot : Borrowed(owner))
                bot->UpdatePvP(true, true);
            KeepParty(Borrowed(owner));

            Pack pack;
            pack.guildId = guildId;
            pack.owner = owner;
            pack.mapId = request.mapId;
            pack.goal = request.goal;
            pack.until = now + time_t(std::max<uint32>(5, settings.packMinutes)) * MINUTE;
            _packs.push_back(pack);
            LOG_INFO("playerbots.coa", "CoA World: a pack of guild {} is out ({} bots, map {})", guildId, got, request.mapId);
        }

        // #198: the pack is one party (a raid above five) led by one of its members. The others follow that leader as
        // the members of a party a bot leads do (master, follow, no queue of their own); the leader queues the party
        // for a battleground (BGJoinAction, joinAsGroup). A member out of the party joins it again, and when the
        // leader is gone a member takes the lead. Not while a member is in a battleground (UpdatePacks).
        static void KeepParty(std::vector<Player*> const& members)
        {
            if (members.empty())
                return;
            auto const inPack = [&members](ObjectGuid guid)
            {
                return std::any_of(members.begin(), members.end(), [guid](Player* bot) { return bot->GetGUID() == guid; });
            };

            // The pack's party: the one a member leads, or one whose leader logged out.
            Group* group = nullptr;
            for (Player* bot : members)
            {
                Group* const party = bot->GetGroup();
                if (!party)
                    continue;
                if (inPack(party->GetLeaderGUID()))
                {
                    group = party;
                    break;
                }
                if (!group && !ObjectAccessor::FindConnectedPlayer(party->GetLeaderGUID()))
                    group = party;
            }

            Player* leader = nullptr;
            if (group)
            {
                leader = ObjectAccessor::FindPlayer(group->GetLeaderGUID());
                if (!leader || !inPack(leader->GetGUID()))
                {
                    leader = *std::find_if(members.begin(), members.end(), [group](Player* bot) { return bot->GetGroup() == group; });
                    group->ChangeLeader(leader->GetGUID());
                    group->SendUpdate();
                }
            }
            else
            {
                auto const alone = std::find_if(members.begin(), members.end(), [](Player* bot) { return !bot->GetGroup(); });
                if (alone == members.end())
                    return;
                leader = *alone;
                group = new Group;
                if (!group->Create(leader))
                {
                    delete group;
                    return;
                }
                sGroupMgr->AddGroup(group);
            }

            for (Player* bot : members)
            {
                if (bot == leader)
                    continue;
                if (!bot->GetGroup())
                {
                    if (CoaPvpPack::NeedsRaid(group->GetMembersCount() + 1) && !group->isRaidGroup())
                        group->ConvertToRaid();
                    if (!group->AddMember(bot))
                        continue;
                }
                // In a party of someone else's (a real player's): left there.
                if (bot->GetGroup() != group)
                    continue;
                PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot);
                if (botAI && botAI->GetMaster() != leader)
                {
                    botAI->SetMaster(leader);
                    botAI->ResetStrategies();
                    botAI->ChangeStrategy("+follow,-lfg,-bg", BOT_STATE_NON_COMBAT);
                }
            }
            if (PlayerbotAI* leaderAI = GET_PLAYERBOT_AI(leader); leaderAI && leaderAI->GetMaster())
            {
                leaderAI->SetMaster(nullptr);
                leaderAI->ResetStrategies();
            }
        }

        // The party ends with the pack: its members are on their own again, with their usual strategies, and those
        // brought from afar go home.
        static void BreakUp(Pack const& pack)
        {
            std::vector<Player*> const members = Connected(pack.owner);
            for (Player* bot : members)
            {
                Group* const party = PartyOf(bot);
                if (party && std::any_of(members.begin(), members.end(),
                        [party](Player* member) { return member->GetGUID() == party->GetLeaderGUID(); }))
                {
                    party->Disband();
                    break;
                }
            }
            for (Player* bot : members)
                if (PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot); botAI && bot->IsInWorld())
                {
                    botAI->SetMaster(nullptr);
                    botAI->ResetStrategies();
                }
            ReleaseBots(pack.owner, true);
        }

        std::vector<Pack> _packs;
        uint32 _packTimer = 0;
        Skirmish _skirmish;
        std::vector<Defence> _defences;
        time_t _cooldown[6] = { 0, 0, 0, 0, 0, 0 };
        bool _scheduled = false;
        int64 _skirmishTimer = 0;
        uint32 _checkTimer = 0;
    };

    PvpManager& Pvp() { return PvpManager::Instance(); }

    void LoadSettings()
    {
        auto key = [](char const* name) { return std::string(PREFIX) + name; };
        settings.enabled = sConfigMgr->GetOption<bool>(key("Enable"), true, false);
        settings.skirmishEnabled = sConfigMgr->GetOption<bool>(key("Skirmish.Enable"), true, false);
        settings.skirmishIntervalMin = sConfigMgr->GetOption<uint32>(key("Skirmish.IntervalMin"), 45, false);
        settings.skirmishIntervalMax = sConfigMgr->GetOption<uint32>(key("Skirmish.IntervalMax"), 90, false);
        settings.skirmishDuration = sConfigMgr->GetOption<uint32>(key("Skirmish.DurationMinutes"), 20, false);
        settings.skirmishBotsPerSide = std::min<uint32>(40, sConfigMgr->GetOption<uint32>(key("Skirmish.BotsPerSide"), 8, false));
        settings.defenceEnabled = sConfigMgr->GetOption<bool>(key("CapitalDefence.Enable"), true, false);
        settings.defenceMinAttackers = sConfigMgr->GetOption<uint32>(key("CapitalDefence.MinAttackers"), 3, false);
        settings.defenceDefendersPerAttacker = std::min<uint32>(20, sConfigMgr->GetOption<uint32>(key("CapitalDefence.DefendersPerAttacker"), 4, false));
        settings.defenceMaxDefenders = std::min<uint32>(200, sConfigMgr->GetOption<uint32>(key("CapitalDefence.MaxDefenders"), 40, false));
        settings.defenceCooldown = sConfigMgr->GetOption<uint32>(key("CapitalDefence.CooldownMinutes"), 10, false);
        settings.botsLevelRange = sConfigMgr->GetOption<uint32>(key("BotsLevelRange"), 5, false);
        settings.packsEnabled = sConfigMgr->GetOption<bool>(key("Packs.Enable"), true, false);
        settings.packs = CoaPvpPack::ParsePacks(sConfigMgr->GetOption<std::string>(key("Packs.Guilds"), "", false));
        settings.packsPerGuild = std::min<uint32>(10, sConfigMgr->GetOption<uint32>(key("Packs.PerGuild"), 2, false));
        settings.packMinutes = sConfigMgr->GetOption<uint32>(key("Packs.Minutes"), 30, false);
    }
}

namespace CoaWorld
{
    uint32 BorrowPvpFighters(uint32 owner, BorrowRequest request)
    {
        // #185: the members of a PvP guild first, then anyone under a PvP ruleset for the places left.
        uint32 const wanted = request.count;
        uint32 got = 0;
        RefreshPvpGuilds();
        if (!g_pvpGuilds.empty())
        {
            request.filter = &PvpGuildFighter;
            got = BorrowBots(owner, request);
        }
        if (got < wanted)
        {
            request.count = wanted - got;
            request.filter = &HasPvpRuleset;
            got += BorrowBots(owner, request);
        }
        return got;
    }

    uint32 SendPvpPacksTo(uint32 mapId, Position const& goal, uint32 minLevel, uint32 maxLevel)
    {
        return Pvp().SendPacksTo(mapId, goal, minLevel, maxLevel);
    }
}

bool CoaWorldInPvpPack(ObjectGuid guid)
{
    if (!g_anyPackBot.load(std::memory_order_acquire))
        return false;
    std::lock_guard<std::mutex> lock(g_packBotsLock);
    return g_packBots.count(guid) != 0;
}

class CoaWorldPvpWorldScript : public WorldScript
{
public:
    CoaWorldPvpWorldScript()
        : WorldScript("CoaWorldPvpWorldScript", { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE })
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
        if (settings.enabled || Pvp().Busy())
            Pvp().Update(diff);
    }
};

class CoaWorldPvpCommandScript : public CommandScript
{
public:
    CoaWorldPvpCommandScript() : CommandScript("CoaWorldPvpCommandScript") { }

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable pvpTable = {
            { "status",   HandleStatus,   SEC_GAMEMASTER, Console::Yes },
            { "skirmish", HandleSkirmish, SEC_GAMEMASTER, Console::Yes },
            { "stop",     HandleStop,     SEC_GAMEMASTER, Console::Yes },
        };
        static ChatCommandTable worldTable = {
            { "pvp", pvpTable },
        };
        static ChatCommandTable commandTable = {
            { "coaworld", worldTable },
        };
        return commandTable;
    }

    static bool HandleStatus(ChatHandler* handler)
    {
        handler->SendSysMessage(Pvp().Status());
        return true;
    }

    // .coaworld pvp skirmish [1-4]
    static bool HandleSkirmish(ChatHandler* handler, Optional<uint32> front)
    {
        Front const* only = nullptr;
        if (front)
        {
            if (!*front || *front > FRONTS.size())
            {
                handler->SendSysMessage("No such front. The fronts: " + FrontList());
                handler->SetSentErrorMessage(true);
                return false;
            }
            only = &FRONTS[*front - 1];
        }
        std::string why;
        if (!settings.enabled)
            why = "World PvP is switched off (AiPlayerbot.CoaWorld.WorldPvp.Enable = 0).";
        if (!settings.enabled || !Pvp().StartSkirmish(only, &why))
        {
            handler->SendSysMessage("No skirmish started. " + why);
            handler->SetSentErrorMessage(true);
            return false;
        }
        handler->SendSysMessage(Pvp().Status());
        return true;
    }

    static bool HandleStop(ChatHandler* handler)
    {
        Pvp().StopAll();
        handler->SendSysMessage(Pvp().Status());
        return true;
    }
};

void AddSC_coa_world_pvp()
{
    new CoaWorldPvpWorldScript();
    new CoaWorldPvpCommandScript();
}
