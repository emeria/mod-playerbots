/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COAGUILDTALKRULES_H
#define _PLAYERBOT_COAGUILDTALKRULES_H

// CoA home (emeria/coa-home-server#186): a guild's talk style, kept free of the game so that
// tests/coa_guild_talk_rules.cpp can run it. The first style is the Murloc tribes': a murloc sound mixed into
// some of the lines the server writes for a member (guild chat, channels, say and yell).
//
// A guild has the style through its race list (#184): it has one, and every race in it is a Murloc race.

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

namespace CoaGuildTalk
{
// A chat line the client takes: 255 bytes.
constexpr std::size_t MaxLine = 255;

inline bool IsMurlocGuild(std::vector<std::uint8_t> const& guildRaces, std::vector<std::uint8_t> const& murlocRaces)
{
    if (guildRaces.empty() || murlocRaces.empty())
        return false;
    return std::all_of(guildRaces.begin(), guildRaces.end(), [&murlocRaces](std::uint8_t race)
    {
        return std::find(murlocRaces.begin(), murlocRaces.end(), race) != murlocRaces.end();
    });
}

// Whether the line already carries a murloc sound (a reply written from a Murloc's character card has them).
inline bool HasMurlocSound(std::string const& text)
{
    std::string lower(text);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return lower.find("mrgl") != std::string::npos || lower.find("rwl") != std::string::npos ||
           lower.find("mrrg") != std::string::npos;
}

// Whether the line is talk a sound can go with: it has a word of two letters or more, it is no command, and it
// leaves room for the sound.
inline bool TakesSound(std::string const& text)
{
    if (text.empty() || text.size() + 12 > MaxLine)
        return false;
    char const first = text.front();
    if (first == '.' || first == '/' || first == '!' || first == '#' || first == '@')
        return false;
    std::size_t run = 0;
    for (unsigned char c : text)
    {
        run = std::isalpha(c) ? run + 1 : 0;
        if (run >= 2)
            return true;
    }
    return false;
}

// The line with a murloc sound mixed in, or the line as it is.
// chance: percent of lines that get one. roll: 0 to 99. pick: any number; it chooses the sound and its place.
// The sound goes in front, at the end, or between two sentences (only in a line without a link, so that no link
// is cut). The words of the line are never changed and never left out: a line is never a sound alone.
inline std::string WithMurlocSound(std::string const& text, std::uint32_t chance, std::uint32_t roll, std::uint32_t pick)
{
    if (roll >= chance || !TakesSound(text) || HasMurlocSound(text))
        return text;

    static constexpr char const* sounds[] = { "Mrgl", "Mrglgl", "Rwlrwl", "Mrgl mrgl", "Mrglglgl" };
    std::string const sound = sounds[pick % 5];
    std::uint32_t const place = (pick / 5) % 3;

    if (place == 0)
        return sound + "! " + text;

    if (place == 1 && text.find('|') == std::string::npos)
    {
        // After the first sentence, when another one follows.
        for (std::size_t i = 0; i + 2 < text.size(); ++i)
            if ((text[i] == '.' || text[i] == '!' || text[i] == '?') && text[i + 1] == ' ' &&
                std::isalpha(static_cast<unsigned char>(text[i + 2])))
                return text.substr(0, i + 2) + sound + "! " + text.substr(i + 2);
    }

    unsigned char const last = static_cast<unsigned char>(text.back());
    if (std::isalnum(last))
    {
        std::string lower(sound);
        lower[0] = char(std::tolower(static_cast<unsigned char>(lower[0])));
        return text + ", " + lower + ".";
    }
    return text + " " + sound + "!";
}
}  // namespace CoaGuildTalk

#endif
