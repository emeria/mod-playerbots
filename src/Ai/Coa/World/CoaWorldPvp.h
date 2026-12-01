/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

/*
 * CoA World: what the world PvP code (CoaWorldPvp.cpp) lends to the other PvP events, such as the contested chest
 * (CoaWorldChest.cpp, emeria/coa-home-server#258). World thread only.
 */

#ifndef COA_WORLD_PVP_H
#define COA_WORLD_PVP_H

#include "CoaWorldBots.h"

namespace CoaWorld
{
    // Borrows up to request.count fighters of request.team for owner, as a skirmish does: the members of a PvP guild
    // first, then any bot under a PvP ruleset. request.filter is ignored. Returns how many it got.
    uint32 BorrowPvpFighters(uint32 owner, BorrowRequest request);

    // The PvP guild packs out now on mapId, whose leader is between minLevel and maxLevel and that are not in a
    // battleground or its queue, head for goal. Returns how many packs go.
    uint32 SendPvpPacksTo(uint32 mapId, Position const& goal, uint32 minLevel, uint32 maxLevel);
}

#endif
