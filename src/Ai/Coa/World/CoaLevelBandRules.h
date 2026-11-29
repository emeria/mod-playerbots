/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COALEVELBANDRULES_H
#define _PLAYERBOT_COALEVELBANDRULES_H

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

// CoA home (emeria/coa-home-server#100, the owner's rule of 29/11): AiPlayerbot.CoaLevelBands gives level bands a
// minimum share of the random bots online, "1-20:40,21-40:40" for at least 40% at 1-20 and at least 40% at 21-40.
// What is left over (20% there) may sit anywhere from the minimum level to the level cap. Applied when a bot logs in:
// a bot whose own place can spare it moves into the band that is furthest short. A bot above the cap always moves.
// Pure rules.
namespace CoaLevelBands
{
struct Band
{
    uint32_t lower = 0;
    uint32_t upper = 0;
    uint32_t percent = 0;
};

// "1-20:40,21-40:40" -> bands. A piece that doesn't read as lower-upper:percent is dropped; shares above 100 in
// total are cut at 100.
inline std::vector<Band> Parse(std::string const& text)
{
    std::vector<Band> bands;
    uint32_t total = 0;
    size_t pos = 0;
    while (pos <= text.size())
    {
        size_t const end = std::min(text.find(',', pos), text.size());
        std::string const piece = text.substr(pos, end - pos);
        pos = end + 1;
        size_t const dash = piece.find('-');
        size_t const colon = piece.find(':');
        if (dash == std::string::npos || colon == std::string::npos || colon < dash)
            continue;
        Band band;
        band.lower = uint32_t(std::strtoul(piece.substr(0, dash).c_str(), nullptr, 10));
        band.upper = uint32_t(std::strtoul(piece.substr(dash + 1, colon - dash - 1).c_str(), nullptr, 10));
        band.percent = uint32_t(std::strtoul(piece.substr(colon + 1).c_str(), nullptr, 10));
        if (!band.lower || band.upper < band.lower || !band.percent || total >= 100)
            continue;
        band.percent = std::min(band.percent, 100 - total);
        total += band.percent;
        bands.push_back(band);
    }
    return bands;
}

// The bands as they apply under a level cap and above a minimum level: cut to [minLevel, cap], dropped when nothing
// of them is left (a 21-40 band with a cap of 15).
inline std::vector<Band> Clamp(std::vector<Band> bands, uint32_t minLevel, uint32_t cap)
{
    std::vector<Band> out;
    for (Band band : bands)
    {
        band.lower = std::max(band.lower, minLevel);
        band.upper = std::min(band.upper, cap);
        if (band.lower <= band.upper)
            out.push_back(band);
    }
    return out;
}

// Index of the band holding this level, -1 when none does.
inline int BandOf(std::vector<Band> const& bands, uint32_t level)
{
    for (size_t i = 0; i < bands.size(); ++i)
        if (level >= bands[i].lower && level <= bands[i].upper)
            return int(i);
    return -1;
}

// Bots a band needs for its share of `total`, rounded up.
inline uint32_t Needed(Band const& band, uint32_t total) { return (band.percent * total + 99) / 100; }

struct Move
{
    bool move = false;
    uint32_t lower = 0;  // the new level is drawn in lower..upper
    uint32_t upper = 0;
};

// Where a bot that logs in at `level` goes. `counts[i]` is the number of random bots online in bands[i], this bot
// included, and `total` all random bots online, this bot included. `floorLevel` is the lowest level this bot may be
// given (the Death Knight start for a Death Knight, else the minimum level).
// - Above the cap: into the band furthest short, else anywhere up to the cap.
// - Else, when a band other than its own is short and its own place can spare it (it is in no band, or its band
//   keeps its share without it): into the band furthest short.
// - Else it stays.
inline Move Decide(std::vector<Band> const& bands, std::vector<uint32_t> const& counts, uint32_t total, uint32_t level,
                   uint32_t cap, uint32_t floorLevel)
{
    Move move;
    int const own = level > cap ? -1 : BandOf(bands, level);

    int target = -1;
    uint32_t shortBy = 0;
    for (size_t i = 0; i < bands.size(); ++i)
    {
        if (int(i) == own || bands[i].upper < floorLevel)
            continue;
        uint32_t const needed = Needed(bands[i], total);
        if (counts[i] < needed && needed - counts[i] > shortBy)
        {
            shortBy = needed - counts[i];
            target = int(i);
        }
    }

    if (level > cap)
    {
        move.move = true;
        if (target >= 0)
        {
            move.lower = std::max(bands[target].lower, floorLevel);
            move.upper = bands[target].upper;
        }
        else
        {
            move.lower = std::min(floorLevel, std::max(cap, floorLevel));
            move.upper = std::max(cap, floorLevel);
        }
        return move;
    }

    if (target < 0)
        return move;
    if (own >= 0 && counts[own] < Needed(bands[own], total) + 1)
        return move;  // its own band would fall under its share

    move.move = true;
    move.lower = std::max(bands[target].lower, floorLevel);
    move.upper = bands[target].upper;
    return move;
}
}  // namespace CoaLevelBands

#endif
