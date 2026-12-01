/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef COA_BOT_MAP_RULES_H
#define COA_BOT_MAP_RULES_H

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

// Your bots on the world map (emeria/coa-home-server#116). A map addon (OpenMap) whispers its own player
// "SQBW\tMAP?" while its map is open, every few seconds, never more; "SQBW\tMAP?\tZ" also asks how many random bots
// are in each zone. The answer, addon whispers from the player to the player, prefix "SQBW\t":
//
//   MAPB\t<name>\t<level>\t<class id>\t<class name>\t<map>\t<x>\t<y>\t<zone>\t<doing>\t<kind>   one per bot
//   MAPZ\t<zone>:<count>,<zone>:<count>,...                                                 zone counts, as many lines as needed
//   -                                                                                        the end
//
// The bots are the asker's: bots in its group (kind "g") and its own alts logged in as bots (kind "a"), at most
// MAX_BOTS. <map> is the map (instance) id, <x> and <y> the server's position in whole yards (the client's world
// map runs the other way round: its x is the server's y). <doing> is one word, DoingWord below.
//
// The server sends nothing unless asked, and answers a player at most once every MIN_GAP_MS. The zone counts are
// counted at most once every ZONE_CACHE_MS for the whole server, so ~3,000 bots cost one pass every 30 s at most.
// Pure rules, tested alone (tests/coa_bot_map_rules.cpp).
namespace CoaBotMap
{
constexpr char const* PREFIX = "SQBW\t";
constexpr std::size_t MAX_LINE = 255 - 5;         // an addon message holds 255 bytes with "SQBW\t"
constexpr std::size_t MAX_BOTS = 40;
constexpr std::size_t MAX_ZONES = 200;
constexpr std::uint64_t MIN_GAP_MS = 2000;
constexpr std::uint64_t ZONE_CACHE_MS = 30000;

enum class Request
{
    None,       // not this request
    Bots,       // "SQBW\tMAP?"
    BotsZones,  // "SQBW\tMAP?\tZ"
};

inline Request ParseRequest(std::string const& msg)
{
    if (msg == "SQBW\tMAP?")
        return Request::Bots;
    if (msg == "SQBW\tMAP?\tZ")
        return Request::BotsZones;
    return Request::None;
}

// A text field made safe for a line: no tab or control character, at most `most` bytes; empty: "-".
inline std::string Field(std::string const& text, std::size_t most = 24)
{
    std::string out;
    for (char c : text)
        if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7F && out.size() < most)
            out += c;
    return out.empty() ? "-" : out;
}

// What a bot is doing, as far as the server can tell cheaply, most telling first.
struct State
{
    bool dead = false;
    bool fighting = false;
    bool onTaxi = false;
    bool battleground = false;
    bool arena = false;
    bool raid = false;
    bool dungeon = false;
    bool resting = false;   // in an inn or a city
    bool mounted = false;
};

inline char const* DoingWord(State const& s)
{
    if (s.dead)
        return "dead";
    if (s.arena)
        return "arena";
    if (s.battleground)
        return "bg";
    if (s.fighting)
        return "fight";
    if (s.onTaxi)
        return "taxi";
    if (s.raid)
        return "raid";
    if (s.dungeon)
        return "dungeon";
    if (s.mounted)
        return "travel";
    if (s.resting)
        return "rest";
    return "world";
}

struct Bot
{
    std::string name;
    std::uint32_t level = 0;
    std::uint32_t classId = 0;
    std::string className;
    std::uint32_t map = 0;
    float x = 0;
    float y = 0;
    std::uint32_t zone = 0;
    State state;
    bool inGroup = false;
};

inline std::string Yards(float v)
{
    long long const r = static_cast<long long>(v < 0 ? v - 0.5f : v + 0.5f);
    return std::to_string(r);
}

// One bot's line, without the prefix.
inline std::string BotLine(Bot const& b)
{
    return "MAPB\t" + Field(b.name) + "\t" + std::to_string(b.level) + "\t" + std::to_string(b.classId) + "\t" +
           Field(b.className) + "\t" + std::to_string(b.map) + "\t" + Yards(b.x) + "\t" + Yards(b.y) + "\t" +
           std::to_string(b.zone) + "\t" + DoingWord(b.state) + "\t" + (b.inGroup ? "g" : "a");
}

// The zone counts as lines without the prefix, the busiest zones first, at most MAX_ZONES zones. Zone 0 (unknown)
// is left out. No line when no zone has a bot.
inline std::vector<std::string> ZoneLines(std::map<std::uint32_t, std::uint32_t> const& counts)
{
    std::vector<std::pair<std::uint32_t, std::uint32_t>> list;
    for (auto const& [zone, n] : counts)
        if (zone && n)
            list.emplace_back(zone, n);
    std::stable_sort(list.begin(), list.end(), [](auto const& a, auto const& b) { return a.second > b.second; });
    if (list.size() > MAX_ZONES)
        list.resize(MAX_ZONES);

    std::vector<std::string> lines;
    std::string line;
    for (auto const& [zone, n] : list)
    {
        std::string const item = std::to_string(zone) + ":" + std::to_string(n);
        if (!line.empty() && line.size() + 1 + item.size() > MAX_LINE)
        {
            lines.push_back(line);
            line.clear();
        }
        line += line.empty() ? "MAPZ\t" + item : "," + item;
    }
    if (!line.empty())
        lines.push_back(line);
    return lines;
}

// One answer per player every MIN_GAP_MS; lastMs is the player's last answer (0: none yet).
inline bool Allowed(std::uint64_t lastMs, std::uint64_t nowMs)
{
    return !lastMs || nowMs - lastMs >= MIN_GAP_MS;
}

// Whether the zone counts made at `madeMs` (0: never) must be counted again.
inline bool ZonesStale(std::uint64_t madeMs, std::uint64_t nowMs)
{
    return !madeMs || nowMs - madeMs >= ZONE_CACHE_MS;
}
}  // namespace CoaBotMap

#endif
