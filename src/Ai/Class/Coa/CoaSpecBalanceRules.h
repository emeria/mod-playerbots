/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_COASPECBALANCERULES_H
#define PLAYERBOTS_COASPECBALANCERULES_H

#include <array>
#include <cstdint>

// A new random bot's role (AiPlayerbot.CoaSpecBalance.*): the role the online bots of its level bracket are most
// short of, measured against target shares, among the roles its class can play. Roles are 0 damage, 1 tank, 2 heal,
// as CoaRole. With too few bots counted, or no role short, the bot keeps the role its guid gives it.
namespace CoaSpecBalance
{
// The bracket a level counts in: levels 10-19 together with width 10. Width 0 counts every level together.
inline uint32_t BracketOf(uint32_t level, uint32_t width) { return width ? level / width : 0; }

// The target share of each role in percent. Tank and heal are capped so their sum stays at most 100;
// damage takes the rest.
inline std::array<uint32_t, 3> Targets(uint32_t tankPct, uint32_t healPct)
{
    uint32_t const tank = tankPct > 100 ? 100 : tankPct;
    uint32_t const heal = healPct > 100 - tank ? 100 - tank : healPct;
    return { 100 - tank - heal, tank, heal };
}

// counts: online specialized bots of the bracket by role. canPlay: the class has a specialization of that role.
// guidRole: the role the bot's guid gives it, kept when nothing is short or when fewer than minBots are counted.
inline uint8_t PickRole(std::array<uint32_t, 3> const& counts, std::array<bool, 3> const& canPlay, uint32_t tankPct,
                        uint32_t healPct, uint32_t minBots, uint8_t guidRole)
{
    uint32_t const total = counts[0] + counts[1] + counts[2];
    if (!total || total < minBots)
        return guidRole;

    std::array<uint32_t, 3> const targets = Targets(tankPct, healPct);
    // Shortfall in bots times 100: target share of the total minus what is online. Positive means short.
    int64_t best = 0;
    uint8_t picked = guidRole;
    for (uint8_t role = 0; role < 3; ++role)
    {
        if (!canPlay[role])
            continue;
        int64_t const shortfall = int64_t(targets[role]) * total - int64_t(counts[role]) * 100;
        // Strictly more short wins; on a tie the guid's role stays.
        if (shortfall > best || (shortfall == best && shortfall > 0 && role == guidRole))
        {
            best = shortfall;
            picked = role;
        }
    }
    return picked;
}
}  // namespace CoaSpecBalance

#endif
