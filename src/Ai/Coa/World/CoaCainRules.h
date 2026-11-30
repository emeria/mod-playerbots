/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COACAINRULES_H
#define _PLAYERBOT_COACAINRULES_H

#include "CoaPermanentRules.h"

#include <cstdint>
#include <string>

// CoA home (emeria/coa-home-server#194): Deckard Cain stands by each city's guild master. His menu puts a player
// in a bot guild of the player's side, or back in the players' guild (CoaCain.cpp). Pure rules.
namespace CoaCainRules
{
using CoaPermanentRules::Theme;

// creature_template.entry and npc_text.ID in the module's world SQL.
constexpr uint32_t NPC_ENTRY = 994194;
constexpr uint32_t NPC_TEXT = 994194;

// The client shows 32 menu lines at most. A page keeps room for "more" and "back".
constexpr uint32_t PAGE_SIZE = 28;

// What is known of one guild for one player.
struct Pick
{
    bool exists = false;       // the guild is still there
    bool home = false;         // the players' guild
    bool botLed = false;       // its leader is a random bot
    bool sameSide = false;     // the leader is of the player's side (the players' guild: or both sides may mix)
    bool raceAllowed = false;  // #184: the guild has no race list, or the player's race is on it
    bool levelFits = false;    // a leveling guild keeps to its level range
    bool hasPlace = false;     // under the game's member limit
    bool current = false;      // the player is in it now
    bool leadsOwn = false;     // the player leads the guild they are in now
};

enum class Refusal : uint8_t
{
    None,
    Gone,
    NotListed,
    Current,
    OtherSide,
    Race,
    Level,
    Full,
    Leader
};

// Asked again when the player picks a line: a menu choice can be sent by hand, and the guild can have changed
// since the menu was drawn.
inline Refusal Check(Pick const& pick)
{
    if (!pick.exists)
        return Refusal::Gone;
    if (!pick.home && !pick.botLed)
        return Refusal::NotListed;
    if (pick.current)
        return Refusal::Current;
    if (!pick.sameSide)
        return Refusal::OtherSide;
    if (!pick.raceAllowed)
        return Refusal::Race;
    if (!pick.levelFits)
        return Refusal::Level;
    if (!pick.hasPlace)
        return Refusal::Full;
    if (pick.leadsOwn)
        return Refusal::Leader;
    return Refusal::None;
}

// A line of his menu. A player who leads a guild still sees the list, and is told why on the pick.
inline bool Listed(Pick pick)
{
    pick.leadsOwn = false;
    return Check(pick) == Refusal::None;
}

inline char const* RefusalText(Refusal refusal)
{
    switch (refusal)
    {
        case Refusal::Gone:
            return "That guild is no more.";
        case Refusal::NotListed:
            return "That guild is not one of mine to open.";
        case Refusal::Current:
            return "You are in that guild already.";
        case Refusal::OtherSide:
            return "That guild is of the other side.";
        case Refusal::Race:
            return "That guild does not take your race.";
        case Refusal::Level:
            return "That guild is not for your level.";
        case Refusal::Full:
            return "That guild is full.";
        case Refusal::Leader:
            return "You lead a guild. Hand it to another member or disband it first.";
        default:
            return "";
    }
}

// What a themed guild is, for its menu line: "leveling guild, levels 1 to 30", "PvP guild, Murloc only".
// raceNames: CoaPermanentRules::RaceNamesText of the guild's race list, empty without a list.
inline std::string ThemeText(Theme theme, uint32_t minLevel, uint32_t maxLevel, std::string const& raceNames)
{
    std::string text;
    switch (theme)
    {
        case Theme::Raid:
            text = "raid guild";
            break;
        case Theme::Leveling:
            text = "leveling guild";
            break;
        case Theme::Merchant:
            text = "merchant guild";
            break;
        case Theme::Pvp:
            text = "PvP guild";
            break;
        default:
            return "";
    }
    if (theme == Theme::Leveling)
        maxLevel = CoaPermanentRules::LevelingTop(maxLevel);
    if (maxLevel)
        text += ", levels " + std::to_string(minLevel ? minLevel : 1) + " to " + std::to_string(maxLevel);
    else if (minLevel)
        text += ", level " + std::to_string(minLevel) + " and up";
    if (!raceNames.empty())
        text += ", " + raceNames + " only";
    return text;
}

inline std::string JoinLine(std::string const& guild, std::string const& themeText)
{
    return themeText.empty() ? "Join " + guild : "Join " + guild + " (" + themeText + ")";
}

inline std::string HomeLine(std::string const& guild) { return "Go back to " + guild; }

// The yes/no box on a line. A player in a guild leaves it by saying yes.
inline std::string ConfirmText(std::string const& current, std::string const& guild)
{
    return current.empty() ? "Join " + guild + "?" : "Leave " + current + " and join " + guild + "?";
}

// Page "page" (from 0) of "count" lines: the first line's index, how many lines, and whether a page follows.
struct Page
{
    uint32_t first = 0;
    uint32_t lines = 0;
    bool more = false;
};

inline Page PageOf(uint32_t count, uint32_t page)
{
    Page result;
    result.first = page * PAGE_SIZE;
    if (result.first >= count)
    {
        result.first = 0;
        page = 0;
    }
    result.lines = count - result.first < PAGE_SIZE ? count - result.first : PAGE_SIZE;
    result.more = result.first + result.lines < count;
    return result;
}
}  // namespace CoaCainRules

#endif
