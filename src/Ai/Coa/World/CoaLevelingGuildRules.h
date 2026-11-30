/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COALEVELINGGUILDRULES_H
#define _PLAYERBOT_COALEVELINGGUILDRULES_H

#include "CoaPermanentRules.h"

#include <cctype>
#include <cstdint>
#include <ctime>
#include <initializer_list>
#include <string>

// CoA home (emeria/coa-home-server#107): what the theme "leveling" changes for a guild (CoaWorldLevelingGuild.cpp).
// The guild's range is min_level to max_level of its row in playerbots_themed_guilds; without a max_level it is for
// characters under 30. Pure rules, tested in tests/coa_leveling_guild_rules.cpp.
namespace CoaLevelingGuildRules
{
using CoaPermanentRules::LevelingTop;
using CoaPermanentRules::Theme;

inline bool InRange(uint32_t level, uint32_t minLevel, uint32_t maxLevel)
{
    return level >= minLevel && level <= LevelingTop(maxLevel);
}

// May an officer of a guild with this theme take this real player? A leveling guild keeps to its range. The other
// themes have no rule of their own yet.
inline bool MayRecruit(Theme theme, uint32_t playerLevel, uint32_t minLevel, uint32_t maxLevel)
{
    return theme != Theme::Leveling || InRange(playerLevel, minLevel, maxLevel);
}

// A player in a leveling guild's range who asks for a guild is answered by that guild before any other.
inline bool AnswersFirst(Theme theme, uint32_t playerLevel, uint32_t minLevel, uint32_t maxLevel)
{
    return theme == Theme::Leveling && InRange(playerLevel, minLevel, maxLevel);
}

// A member that passed the range leaves, so the guild keeps its spread. Never a real player, a permanent bot or
// the guild's leader.
inline bool MemberLeaves(Theme theme, bool randomBot, bool permanent, bool leader, uint32_t level, uint32_t maxLevel)
{
    return theme == Theme::Leveling && randomBot && !permanent && !leader && level > LevelingTop(maxLevel);
}

// No second offer of the same kind to a player before the rest is over.
inline bool Rested(time_t last, time_t now, uint32_t restSeconds)
{
    return !last || now - last >= time_t(restSeconds);
}

// A helper is of use from two levels under the player to five above: lower it dies, higher it takes the experience.
constexpr uint32_t HELPER_BELOW = 2;
constexpr uint32_t HELPER_ABOVE = 5;
inline bool HelperFits(uint32_t botLevel, uint32_t playerLevel)
{
    return botLevel + HELPER_BELOW >= playerLevel && botLevel <= playerLevel + HELPER_ABOVE;
}

// A member offers to group with a real player in the guild's range who plays alone.
inline bool MayOfferGroup(uint32_t playerLevel, uint32_t minLevel, uint32_t maxLevel, uint32_t botLevel, bool grouped,
                          time_t last, time_t now, uint32_t restSeconds)
{
    return InRange(playerLevel, minLevel, maxLevel) && !grouped && HelperFits(botLevel, playerLevel) &&
           Rested(last, now, restSeconds);
}

// An officer offers the guild to a real player in its range who has no guild and no invitation waiting.
inline bool MayOfferGuild(uint32_t playerLevel, uint32_t minLevel, uint32_t maxLevel, bool inGuild, bool invited,
                          time_t last, time_t now, uint32_t restSeconds)
{
    return InRange(playerLevel, minLevel, maxLevel) && !inGuild && !invited && Rested(last, now, restSeconds);
}

// Two whispers to one player are at least this far apart, whatever their kind.
constexpr uint32_t WHISPER_GAP_SECONDS = 10 * 60;
// An offer waits this long for its answer.
constexpr uint32_t OFFER_SECONDS = 3 * 60;
inline bool OfferOpen(time_t offeredAt, time_t now) { return now >= offeredAt && now - offeredAt <= time_t(OFFER_SECONDS); }

enum class Reply : uint8_t
{
    None,
    Yes,
    No
};

// The player's whisper back, in English or French. Anything else is not an answer and goes on to the bot's own chat.
inline Reply ParseReply(std::string const& text)
{
    std::string words;
    for (unsigned char c : text)
    {
        if (c < 128 && std::isalpha(c))
            words += char(std::tolower(c));
        else if (!words.empty() && words.back() != ' ')
            words += ' ';
    }
    while (!words.empty() && words.back() == ' ')
        words.pop_back();

    for (char const* yes : { "yes", "y", "yeah", "yep", "yes please", "ok", "okay", "sure", "please", "invite", "inv",
                             "oui", "ouais", "oui merci", "d accord", "ok merci", "volontiers" })
        if (words == yes)
            return Reply::Yes;
    for (char const* no : { "no", "n", "nah", "nope", "no thanks", "no thank you", "non", "non merci" })
        if (words == no)
            return Reply::No;
    return Reply::None;
}
}  // namespace CoaLevelingGuildRules

#endif
