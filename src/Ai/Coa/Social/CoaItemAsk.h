/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_COAITEMASK_H
#define PLAYERBOTS_COAITEMASK_H

#include "CoaItemAskRules.h"
#include "Common.h"

#include <functional>

// CoA Live item and quest answers (coa-home-server#123): the facts, read from the server's own data. CoA has custom
// items, changed drop tables and scaled zones, so the world database is the only source that is right here.
// World thread only.
namespace CoaItemAsk
{
using ItemDone = std::function<void(ItemFacts const&)>;

// The facts of an item. Its loot tables are read by one asynchronous query, so the world never waits on it; `done`
// is called by Update once the rows are there, or at once for an item looked up in the last 10 minutes.
void LookupItem(uint32 itemId, uint8 locale, ItemDone done);

// The facts of a quest, from what the server holds in memory.
QuestFacts LookupQuest(uint32 questId, uint8 locale);

// Runs the `done` of the queries that came back.
void Update();
}  // namespace CoaItemAsk

#endif
