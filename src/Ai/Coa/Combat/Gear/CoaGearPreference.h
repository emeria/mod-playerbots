/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_COA_GEAR_PREFERENCE_H
#define PLAYERBOTS_COA_GEAR_PREFERENCE_H

// A bot's armor and weapon preference (emeria/coa-home-server#115), kept per character in
// playerbots_coa_gear_preference. StatsWeightCalculator::CalculateItem applies it, so gearing, equipping from the
// bags, loot and Need rolls all follow it. The rules are in CoaGearPreferenceRule.h.
#include "CoaGearPreferenceRule.h"

class Player;
struct ItemTemplate;

namespace CoaGearPreference
{
    // The character's preference; empty when it has none or the table is missing.
    CoaGearPreferenceRule::Pref Get(Player const* player);

    // Stores the preference (an empty one removes the row). False when the table is missing.
    bool Set(Player const* player, CoaGearPreferenceRule::Pref const& pref);

    // The factor on the item's score for this character (1 without a preference).
    float Factor(Player const* player, ItemTemplate const* proto);

    // Whether the item fits the character's preference (true without one).
    bool Fits(Player const* player, ItemTemplate const* proto);
}

#endif
