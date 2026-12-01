/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COAGUILDROSTERRULES_H
#define _PLAYERBOT_COAGUILDROSTERRULES_H

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

// CoA home (emeria/coa-home-server#255): who a themed guild keeps, invites and removes when it is filled to its
// size, so that no two members share a class and named build until every pair the bots can take is used (#203,
// #226). It was Select-TribeRoster in coa-home-server's guild\Guild.psm1; ".playerbots theme fill" uses it now.
// Pure rules.
namespace CoaGuildRosterRules
{
struct Bot
{
    uint32_t guid = 0;
    uint8_t cls = 0;
    uint32_t level = 0;
    bool online = false;
    bool permanent = false;
    int rank = -1;      // the guild rank of a member (0 the leader); -1 for a candidate
    std::string build;  // the named build the bot has now, '' for none
};

struct Build
{
    std::string key;
    uint8_t cls = 0;
    std::string name;
};

enum class Action : uint8_t
{
    None,
    Keep,    // a member whose build no member before it has, or a repeat it already has
    Build,   // a member that gets a build (it had none, a build of another class, or one a member before it has)
    Invite,  // a candidate that joins and gets a build
    Remove   // a member whose class has no build, or one that would repeat a pair while the guild is full without it
};

struct Row
{
    uint32_t guid = 0;
    uint8_t cls = 0;
    std::string build;
    Action action = Action::None;
};

inline char const* ActionName(Action action)
{
    switch (action)
    {
        case Action::Keep: return "keep";
        case Action::Build: return "build";
        case Action::Invite: return "invite";
        case Action::Remove: return "remove";
        default: return "";
    }
}

// Whether a build's name holds one of the words, in any case.
inline bool Prefers(std::string const& name, std::vector<std::string> const& words)
{
    auto const lower = [](std::string text)
    {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return text;
    };
    std::string const haystack = lower(name);
    for (std::string const& word : words)
        if (!word.empty() && haystack.find(lower(word)) != std::string::npos)
            return true;
    return false;
}

// One row per member and per invited candidate. Members are read leader first, then by rank, then by guid, so
// the same call twice gives the same roster. A build whose name holds a word of `prefer` is given first. New
// members come from the class with the fewest members that still has an unused build and a candidate. Once no
// candidate can take an unused pair, the places left go to repeats: a member whose pair is taken keeps it, the
// others get the least used build of their class, and new members take the least used pair. Candidates are taken
// online first (a bot takes a build at once only while online), then the highest level, then the lowest guid.
// Candidates under minLevel are left out. A permanent member is never removed: with no build of its class it is
// kept with none.
inline std::vector<Row> Select(std::vector<Bot> const& members, std::vector<Bot> const& candidates,
                               std::vector<Build> const& builds, uint32_t size,
                               std::vector<std::string> const& prefer = {}, uint32_t minLevel = 1)
{
    std::vector<Build> sorted = builds;
    std::stable_sort(sorted.begin(), sorted.end(),
                     [&prefer](Build const& a, Build const& b)
                     {
                         bool const pa = Prefers(a.name, prefer);
                         bool const pb = Prefers(b.name, prefer);
                         if (pa != pb)
                             return pa;
                         return a.key < b.key;
                     });
    std::map<uint8_t, std::vector<std::string>> byClass;
    for (Build const& b : sorted)
        byClass[b.cls].push_back(b.key);

    std::map<std::string, uint32_t> uses;
    std::map<uint8_t, uint32_t> count;
    auto const unused = [&](uint8_t cls) -> std::string
    {
        auto const itr = byClass.find(cls);
        if (itr != byClass.end())
            for (std::string const& key : itr->second)
                if (!uses[key])
                    return key;
        return "";
    };
    auto const leastUsed = [&](uint8_t cls) -> std::string
    {
        std::string best;
        auto const itr = byClass.find(cls);
        if (itr != byClass.end())
            for (std::string const& key : itr->second)
                if (best.empty() || uses[key] < uses[best])
                    best = key;
        return best;
    };

    std::vector<Row> rows;
    rows.reserve(members.size() + candidates.size());
    auto const give = [&](std::size_t index, std::string const& build, Action action)
    {
        rows[index].build = build;
        rows[index].action = action;
        if (!build.empty())
            ++uses[build];
        ++count[rows[index].cls];
    };

    // Members whose class has builds but none unused wait for the repeats. A permanent one stays whatever happens.
    struct Waiting
    {
        std::size_t index;
        std::string has;
        bool permanent;
    };
    std::vector<Waiting> waiting;
    auto const staying = [&]() -> uint32_t
    {
        uint32_t n = 0;
        for (Row const& row : rows)
            if (row.action != Action::None && row.action != Action::Remove)
                ++n;
        for (Waiting const& w : waiting)
            if (w.permanent && rows[w.index].action == Action::None)
                ++n;
        return n;
    };

    std::vector<Bot> ordered = members;
    std::stable_sort(ordered.begin(), ordered.end(),
                     [](Bot const& a, Bot const& b)
                     {
                         int const ra = a.rank < 0 ? 99 : a.rank;
                         int const rb = b.rank < 0 ? 99 : b.rank;
                         return ra != rb ? ra < rb : a.guid < b.guid;
                     });
    for (Bot const& m : ordered)
    {
        rows.push_back({m.guid, m.cls, "", Action::None});
        std::size_t const index = rows.size() - 1;
        auto const itr = byClass.find(m.cls);
        bool const valid = !m.build.empty() && itr != byClass.end() &&
                           std::find(itr->second.begin(), itr->second.end(), m.build) != itr->second.end();
        if (valid && !uses[m.build])
        {
            give(index, m.build, Action::Keep);
            continue;
        }
        std::string const key = unused(m.cls);
        if (!key.empty())
            give(index, key, Action::Build);
        else if (itr != byClass.end())
            waiting.push_back({index, valid ? m.build : "", m.permanent});
        else if (m.permanent)
            give(index, "", Action::Keep);
        else
            rows[index].action = Action::Remove;
    }

    std::vector<Bot> pool;
    for (Bot const& c : candidates)
        if (c.level >= minLevel)
            pool.push_back(c);
    std::stable_sort(pool.begin(), pool.end(),
                     [](Bot const& a, Bot const& b)
                     {
                         if (a.online != b.online)
                             return a.online;
                         if (a.level != b.level)
                             return a.level > b.level;
                         return a.guid < b.guid;
                     });
    std::set<uint32_t> taken;
    auto const invite = [&](bool repeat)
    {
        while (staying() < size)
        {
            Bot const* best = nullptr;
            uint32_t bestUses = 0;
            for (Bot const& c : pool)
            {
                if (taken.count(c.guid))
                    continue;
                std::string const key = repeat ? leastUsed(c.cls) : unused(c.cls);
                if (key.empty())
                    continue;
                uint32_t const n = uses[key];
                // The pool is in pick order, so the first candidate of a class is that class's best one.
                if (!best || n < bestUses || (n == bestUses && count[c.cls] < count[best->cls]))
                {
                    best = &c;
                    bestUses = n;
                }
            }
            if (!best)
                break;
            taken.insert(best->guid);
            rows.push_back({best->guid, best->cls, "", Action::None});
            give(rows.size() - 1, repeat ? leastUsed(best->cls) : unused(best->cls), Action::Invite);
        }
    };

    // Unused class and build pairs first, then repeats of the least used ones while places are left.
    invite(false);
    for (Waiting const& w : waiting)
    {
        if (!w.permanent && staying() >= size)
        {
            rows[w.index].action = Action::Remove;
            continue;
        }
        if (!w.has.empty())
            give(w.index, w.has, Action::Keep);
        else
            give(w.index, leastUsed(rows[w.index].cls), Action::Build);
    }
    invite(true);
    return rows;
}
}  // namespace CoaGuildRosterRules

#endif
