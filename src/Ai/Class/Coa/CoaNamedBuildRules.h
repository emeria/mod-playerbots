/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COANAMEDBUILDRULES_H
#define _PLAYERBOT_COANAMEDBUILDRULES_H

// CoA home (emeria/coa-home-server#134): the rules of a named build (one of Ascension Sidekick's sample builds,
// rows of playerbots_coa_named_builds), kept free of the game so that tests/coa_named_build_rules.cpp can run them.
//
// A named build is the finished build: every talent with its last rank, in no order of levels. A bot below the
// level cap holds the part of it that its level pays for (RanksAtLevel).

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace CoaNamedBuildRules
{
struct Talent
{
    std::uint32_t EntryId = 0;
    std::uint8_t Rank = 0;
};

// What the rules read of a Character Advancement entry.
struct Entry
{
    std::uint8_t MaxRank = 0;
    std::uint8_t AECost = 0;         // class tree points a rank costs
    std::uint8_t TECost = 0;         // specialization tree points a rank costs
    std::uint8_t RequiredLevel = 0;
    std::array<std::uint32_t, 3> Required{};  // entries to hold first; 0: none
    std::uint8_t TabAE = 0;          // class tree points to have spent first
    std::uint8_t TabTE = 0;          // specialization tree points to have spent first
};

// Fills `entry` for an id and returns true; false for an id the server does not have.
using EntryLookup = std::function<bool(std::uint32_t, Entry&)>;

// A build's key as GmPanel sends it ("tinker/invention/leveling"): lower-case letters, digits, '-' and '/'.
inline bool ValidKey(std::string const& key)
{
    if (key.empty() || key.size() > 96)
        return false;
    return std::all_of(key.begin(), key.end(), [](char c)
    {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '/';
    });
}

// The `talents` column: "2609:1,5979:2". A piece that is not "<entry>:<rank>" with both above 0 is left out, and
// an entry named twice keeps its highest rank.
inline std::vector<Talent> ParseTalents(std::string const& text)
{
    std::vector<Talent> talents;
    std::size_t start = 0;
    while (start <= text.size())
    {
        std::size_t end = text.find(',', start);
        if (end == std::string::npos)
            end = text.size();
        std::string const piece = text.substr(start, end - start);
        start = end + 1;

        std::size_t const colon = piece.find(':');
        if (colon == std::string::npos || colon == 0 || colon + 1 >= piece.size())
            continue;
        std::string const id = piece.substr(0, colon), rank = piece.substr(colon + 1);
        auto const digits = [](std::string const& s) { return std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }); };
        if (!digits(id) || !digits(rank) || id.size() > 9 || rank.size() > 2)
            continue;
        std::uint32_t const entryId = std::uint32_t(std::strtoul(id.c_str(), nullptr, 10));
        std::uint32_t const wanted = std::uint32_t(std::strtoul(rank.c_str(), nullptr, 10));
        if (!entryId || !wanted)
            continue;

        auto const known = std::find_if(talents.begin(), talents.end(), [entryId](Talent const& t) { return t.EntryId == entryId; });
        if (known == talents.end())
            talents.push_back({ entryId, std::uint8_t(wanted) });
        else
            known->Rank = std::max(known->Rank, std::uint8_t(wanted));
    }
    return talents;
}

// The ranks a bot of `level` holds of the build, in the order they are taken, with `classBudget` class tree points
// and `specBudget` specialization tree points to spend.
//
// Points go to the talents of the lowest level first, one rank at a time, each within the entry's own rules: its
// level, the entries it needs, the points its tree wants spent first. Sidekick's builds do not all keep those rules
// (the site's calculator marks such talents), so the points left after that go to the build's other talents the
// level allows, in the same order: a bot at the level cap holds the build as it was written, as far as its points go.
// Never an entry the server does not have, a rank the entry does not have, or a talent above the bot's level.
inline std::vector<Talent> RanksAtLevel(std::vector<Talent> const& build, EntryLookup const& entryOf, std::uint32_t level,
                                        std::uint32_t classBudget, std::uint32_t specBudget)
{
    struct Row
    {
        Talent Wanted;
        Entry Info;
        std::uint8_t Have = 0;
    };
    std::vector<Row> rows;
    for (Talent const& talent : build)
    {
        Row row;
        row.Wanted = talent;
        if (!talent.EntryId || !entryOf(talent.EntryId, row.Info) || !row.Info.MaxRank)
            continue;
        row.Wanted.Rank = std::min(talent.Rank, row.Info.MaxRank);
        rows.push_back(row);
    }
    std::stable_sort(rows.begin(), rows.end(), [](Row const& a, Row const& b) { return a.Info.RequiredLevel < b.Info.RequiredLevel; });

    std::vector<Talent> taken;
    std::uint32_t classSpent = 0, specSpent = 0;
    auto const held = [&rows](std::uint32_t entryId)
    {
        for (Row const& row : rows)
            if (row.Wanted.EntryId == entryId)
                return row.Have > 0;
        return true;  // not part of the build: nothing the build can do about it
    };

    for (bool const gated : { true, false })
    {
        for (bool progressed = true; progressed;)
        {
            progressed = false;
            for (Row& row : rows)
            {
                Entry const& info = row.Info;
                if (row.Have >= row.Wanted.Rank || info.RequiredLevel > level)
                    continue;
                if (classSpent + info.AECost > classBudget || specSpent + info.TECost > specBudget)
                    continue;
                if (gated)
                {
                    if (info.TabAE > classSpent || info.TabTE > specSpent)
                        continue;
                    if (std::any_of(info.Required.begin(), info.Required.end(),
                                    [&held](std::uint32_t required) { return required && !held(required); }))
                        continue;
                }

                ++row.Have;
                classSpent += info.AECost;
                specSpent += info.TECost;
                auto const known = std::find_if(taken.begin(), taken.end(),
                                                [&row](Talent const& t) { return t.EntryId == row.Wanted.EntryId; });
                if (known == taken.end())
                    taken.push_back({ row.Wanted.EntryId, row.Have });
                else
                    known->Rank = row.Have;
                progressed = true;
                break;
            }
        }
    }
    return taken;
}

// What a bot answers and GmPanel reads, one build a line: "<key> | <spec> | <name> | <author>", with "> " in front
// of the build the bot has.
inline std::string ListLine(std::string const& key, std::string const& spec, std::string const& name,
                            std::string const& author, bool current)
{
    return std::string(current ? "> " : "  ") + key + " | " + spec + " | " + name + " | " + author;
}

// emeria/coa-home-server#244: a build given to a bot while it was offline waits for its next login.
enum class PendingAtLogin
{
    Apply,         // the bot takes the build, then the flag goes
    WaitForLevel,  // under the level of the specializations: the flag goes, the choice stays, as the command does
    Drop           // no build of that key, or one of another class: the choice and the flag both go
};

// What the login does with a pending build: `known` when the key is still in the table, `ownClass` when the build
// is of the bot's class.
inline PendingAtLogin PendingBuildAtLogin(bool known, bool ownClass, std::uint32_t level, std::uint32_t specializationLevel)
{
    if (!known || !ownClass)
        return PendingAtLogin::Drop;
    if (level < specializationLevel)
        return PendingAtLogin::WaitForLevel;
    return PendingAtLogin::Apply;
}
}  // namespace CoaNamedBuildRules

#endif
