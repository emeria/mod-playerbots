/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COAPERMANENTRULES_H
#define _PLAYERBOT_COAPERMANENTRULES_H

#include <cstdint>
#include <string>
#include <vector>

// CoA home (emeria/coa-home-server#107): some random bots are permanent. They keep their level, gear and guild, and
// lead guilds with a theme (raid, leveling, merchant, pvp). The marker is a row in playerbots_permanent_bots, the
// theme a row in playerbots_themed_guilds (CoaPermanent.cpp). Pure rules.
namespace CoaPermanentRules
{
enum class Role : uint8_t
{
    None,
    Member,
    Officer,
    Leader
};

enum class Theme : uint8_t
{
    None,
    Raid,
    Leveling,
    Merchant,
    Pvp
};

inline Role ParseRole(std::string const& text)
{
    if (text == "leader")
        return Role::Leader;
    if (text == "officer")
        return Role::Officer;
    if (text == "member")
        return Role::Member;
    return Role::None;
}

inline char const* RoleName(Role role)
{
    switch (role)
    {
        case Role::Leader:
            return "leader";
        case Role::Officer:
            return "officer";
        case Role::Member:
            return "member";
        default:
            return "";
    }
}

inline Theme ParseTheme(std::string const& text)
{
    if (text == "raid")
        return Theme::Raid;
    if (text == "leveling")
        return Theme::Leveling;
    if (text == "merchant")
        return Theme::Merchant;
    if (text == "pvp")
        return Theme::Pvp;
    return Theme::None;
}

inline char const* ThemeName(Theme theme)
{
    switch (theme)
    {
        case Theme::Raid:
            return "raid";
        case Theme::Leveling:
            return "leveling";
        case Theme::Merchant:
            return "merchant";
        case Theme::Pvp:
            return "pvp";
        default:
            return "";
    }
}

// A command line cut into words. Double quotes keep a guild name with spaces in one word.
inline std::vector<std::string> Words(std::string const& line)
{
    std::vector<std::string> words;
    std::string word;
    bool quoted = false;
    bool open = false;
    for (char c : line)
    {
        if (c == '"')
        {
            quoted = !quoted;
            open = true;
        }
        else if (c == ' ' && !quoted)
        {
            if (open)
                words.push_back(word);
            word.clear();
            open = false;
        }
        else
        {
            word += c;
            open = true;
        }
    }
    if (open)
        words.push_back(word);
    return words;
}

// The "rndbot" console commands that change a bot's level, gear or place.
inline bool ProtectedCommand(std::string const& command)
{
    return command == "init" || command == "clear" || command == "level" || command == "levelup" ||
           command == "refresh" || command == "teleport";
}

// What follows the command word: nothing (every bot), a name, or "force" and a name.
struct Target
{
    std::string name = "%";
    bool named = false;
    bool forced = false;
};

inline Target ParseTarget(std::string const& rest)
{
    Target target;
    std::vector<std::string> const words = Words(rest);
    if (words.empty())
        return target;
    if (words[0] == "force" && words.size() > 1)
    {
        target.forced = true;
        target.name = words[1];
    }
    else
        target.name = words[0];
    target.named = target.name != "%";
    return target;
}

// A protected command reaches a permanent bot only when the bot is named and the word "force" is given.
inline bool MayRun(bool protectedCommand, bool permanent, Target const& target)
{
    return !protectedCommand || !permanent || (target.named && target.forced);
}

// A leveling guild is for characters under 30 unless its row gives a max_level of its own.
constexpr uint32_t LEVELING_TOP_DEFAULT = 29;
inline uint32_t LevelingTop(uint32_t maxLevel) { return maxLevel ? maxLevel : LEVELING_TOP_DEFAULT; }

// Whether a random bot suits a themed guild that takes random bots. minLevel and maxLevel are the guild's own
// range (0: no bound, except a leveling guild's top: LevelingTop). topLevel is the highest level a random bot may
// have now.
inline bool FitsTheme(Theme theme, uint32_t level, uint32_t minLevel, uint32_t maxLevel, uint32_t topLevel,
                      uint32_t professions)
{
    if (minLevel && level < minLevel)
        return false;
    if (maxLevel && level > maxLevel)
        return false;
    switch (theme)
    {
        case Theme::Raid:
            return minLevel || maxLevel || level >= topLevel;
        case Theme::Leveling:
            return level <= LevelingTop(maxLevel);
        case Theme::Merchant:
            return professions >= 2;
        case Theme::Pvp:
            return level >= topLevel || level % 10 == 9;  // the top of a battleground bracket
        default:
            return false;
    }
}

// CoA home (emeria/coa-home-server#184): a themed guild can be limited to some races, as the two Murloc tribes
// are. The list is text in the table: "30" or "30,31". No list: every race.
inline std::vector<uint8_t> ParseRaces(std::string const& text)
{
    std::vector<uint8_t> races;
    uint32_t value = 0;
    bool open = false;
    auto const close = [&]()
    {
        if (open && value >= 1 && value <= 255)
        {
            bool known = false;
            for (uint8_t race : races)
                known = known || race == value;
            if (!known)
                races.push_back(uint8_t(value));
        }
        value = 0;
        open = false;
    };
    for (char c : text)
    {
        if (c >= '0' && c <= '9')
        {
            value = value > 1000 ? value : value * 10 + uint32_t(c - '0');
            open = true;
        }
        else
            close();
    }
    close();
    return races;
}

inline std::string RacesText(std::vector<uint8_t> const& races)
{
    std::string text;
    for (uint8_t race : races)
        text += (text.empty() ? "" : ",") + std::to_string(race);
    return text;
}

inline bool RaceAllowed(std::vector<uint8_t> const& races, uint8_t race)
{
    if (races.empty())
        return true;
    for (uint8_t allowed : races)
        if (allowed == race)
            return true;
    return false;
}

// The names of a guild's races for a line to a player: each name once ("Murloc" for both Murloc races), an empty
// name left out, joined with "or".
inline std::string RaceNamesText(std::vector<std::string> const& names)
{
    std::vector<std::string> kept;
    for (std::string const& name : names)
    {
        bool known = name.empty();
        for (std::string const& other : kept)
            known = known || other == name;
        if (!known)
            kept.push_back(name);
    }
    std::string text;
    for (std::string const& name : kept)
        text += (text.empty() ? "" : " or ") + name;
    return text;
}

// A guild can have a size of its own (the tribes: 30). 0: no size of its own.
inline bool HasRoom(uint32_t members, uint32_t maxMembers) { return !maxMembers || members < maxMembers; }

// Whether a random bot suits a themed guild. A guild with a race list takes any bot of those races inside its
// level range: the race is what its members share, and the theme's own level rule would keep most of them out.
// A guild without a list keeps to FitsTheme.
inline bool FitsGuild(Theme theme, std::vector<uint8_t> const& races, uint8_t race, uint32_t level, uint32_t minLevel,
                      uint32_t maxLevel, uint32_t topLevel, uint32_t professions)
{
    if (!RaceAllowed(races, race))
        return false;
    if (races.empty())
        return FitsTheme(theme, level, minLevel, maxLevel, topLevel, professions);
    return theme != Theme::None && (!minLevel || level >= minLevel) && (!maxLevel || level <= maxLevel);
}

// A random bot without a guild may be put in a guild that has no theme, or in a themed one that is open and fits.
inline bool MayAssign(bool themed, bool openToRandom, bool fits)
{
    return !themed || (openToRandom && fits);
}

// Leaders and officers stay in the world while a real player is online.
inline bool KeepsOnline(Role role, bool realPlayerOnline)
{
    return realPlayerOnline && (role == Role::Leader || role == Role::Officer);
}
}  // namespace CoaPermanentRules

#endif
