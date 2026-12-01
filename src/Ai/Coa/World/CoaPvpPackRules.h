/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COAPVPPACKRULES_H
#define _PLAYERBOT_COAPVPPACKRULES_H

// CoA home (emeria/coa-home-server#185): the rules of the PvP guild theme and of its packs, kept free of the game
// so that tests/coa_pvp_pack_rules.cpp can run them.
//
// A PvP guild's members are picked first for skirmishes, capital defence and battlegrounds. A PvP guild with a
// pack size (the Murloc tribes: 3 to 10) also sends its members out in packs of that size. A pack is one party led by
// one of its members (#198), and queues for a battleground as one. The pack sizes are a setting, by guild name:
// AiPlayerbot.CoaWorld.WorldPvp.Packs.Guilds.

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace CoaPvpPack
{
// The smallest and largest pack a guild forms. max 0: the guild forms no packs.
struct Range
{
    std::uint32_t min = 0;
    std::uint32_t max = 0;
};

constexpr std::uint32_t SmallestPack = 2;
constexpr std::uint32_t LargestPack = 40;

inline std::string Folded(std::string const& text)
{
    std::size_t const first = text.find_first_not_of(" \t\"");
    if (first == std::string::npos)
        return "";
    std::size_t const last = text.find_last_not_of(" \t\"");
    std::string out = text.substr(first, last - first + 1);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return out;
}

// The setting: "Mrglglgl Marines:3-10;Rwlrwl Warband:3-10". One guild a piece, pieces split by ';', the guild's
// name before the last ':', then "<min>-<max>" or one number for both. A piece that does not read, or whose sizes
// are not SmallestPack <= min <= max <= LargestPack, is left out. Names are kept folded (lower case, trimmed).
inline std::vector<std::pair<std::string, Range>> ParsePacks(std::string const& text)
{
    std::vector<std::pair<std::string, Range>> packs;
    std::size_t start = 0;
    while (start <= text.size())
    {
        std::size_t end = text.find(';', start);
        if (end == std::string::npos)
            end = text.size();
        std::string const piece = text.substr(start, end - start);
        start = end + 1;

        std::size_t const colon = piece.rfind(':');
        if (colon == std::string::npos)
            continue;
        std::string const name = Folded(piece.substr(0, colon));
        std::string const sizes = Folded(piece.substr(colon + 1));
        if (name.empty() || sizes.empty())
            continue;

        std::size_t const dash = sizes.find('-');
        std::string const low = sizes.substr(0, dash);
        std::string const high = dash == std::string::npos ? low : sizes.substr(dash + 1);
        auto const number = [](std::string const& s) { return !s.empty() && s.size() <= 3 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; }); };
        if (!number(low) || !number(high))
            continue;
        Range range;
        range.min = std::uint32_t(std::strtoul(low.c_str(), nullptr, 10));
        range.max = std::uint32_t(std::strtoul(high.c_str(), nullptr, 10));
        if (range.min < SmallestPack || range.max < range.min || range.max > LargestPack)
            continue;

        auto const known = std::find_if(packs.begin(), packs.end(), [&name](std::pair<std::string, Range> const& p) { return p.first == name; });
        if (known == packs.end())
            packs.emplace_back(name, range);
        else
            known->second = range;
    }
    return packs;
}

// The pack sizes of a guild, by its name. No sizes (max 0) for a guild the setting does not name.
inline Range RangeOf(std::vector<std::pair<std::string, Range>> const& packs, std::string const& guildName)
{
    std::string const name = Folded(guildName);
    for (auto const& pack : packs)
        if (pack.first == name)
            return pack.second;
    return {};
}

// How many members a new pack asks for: from min to max, by the roll.
inline std::uint32_t PackSize(Range const& range, std::uint32_t roll)
{
    if (!range.max || range.max < range.min)
        return 0;
    return range.min + roll % (range.max - range.min + 1);
}

// Whether that many members are still a pack. Fewer than the guild's smallest pack: it breaks up.
inline bool HoldsTogether(std::size_t members, Range const& range)
{
    return range.max && members >= range.min;
}

// The levels a new pack takes, around the member it gathers around: within levelRange of that member and inside
// its ten levels (10 to 19, 20 to 29...), the brackets of Warsong Gulch, Arathi Basin and the Eye of the Storm. The
// pack queues as one party, and the core takes a party only when every member is in the bracket.
struct Levels
{
    std::uint32_t min = 1;
    std::uint32_t max = 1;
};

inline Levels PackLevels(std::uint32_t level, std::uint32_t levelRange)
{
    std::uint32_t const bandLow = level / 10 * 10;
    Levels out;
    out.min = std::max({ std::uint32_t(1), bandLow, level > levelRange ? level - levelRange : std::uint32_t(1) });
    out.max = std::min(bandLow + 9, level + levelRange);
    return out;
}

// A pack is one party, led by one of its members. A party holds five; a bigger pack is a raid, made one before
// the sixth member joins.
constexpr std::uint32_t PartySize = 5;

inline bool NeedsRaid(std::size_t members)
{
    return members > PartySize;
}

// Whether a pack's time is up. Never while a member is in a battleground or queued for one: the party comes out of
// the battleground whole and is still a pack after it.
inline bool TimeUp(std::int64_t now, std::int64_t until, bool inBattle)
{
    return now >= until && !inBattle;
}

// Battlegrounds: whether a side with `taken` of its `places` filled has room for a party of partySize (1 for a bot
// on its own), queued as one.
inline bool RoomFor(std::uint32_t taken, std::uint32_t places, std::uint32_t partySize)
{
    return taken + std::max<std::uint32_t>(1, partySize) <= places;
}

// Battlegrounds: a bot that is in no PvP guild takes a place only once it has stood open for the head start, so
// that a PvP guild's members, who take it at once, are picked first. No head start: everyone at once.
inline bool HeadStartOver(std::uint32_t openForMs, std::uint32_t headStartMs)
{
    return !headStartMs || openForMs >= headStartMs;
}
}  // namespace CoaPvpPack

#endif
