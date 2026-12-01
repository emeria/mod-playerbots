// Rules of a named build (emeria/coa-home-server#134): the key, the talents column, and the part of a build a bot
// holds at its level.
#include "CoaNamedBuildRules.h"

#include <cassert>
#include <map>
#include <string>
#include <vector>

int main()
{
    using namespace CoaNamedBuildRules;

    // Keys are the site's build ids.
    assert(ValidKey("tinker/invention/leveling"));
    assert(ValidKey("witch-doctor/brewing/m-high-dungeon"));
    assert(!ValidKey(""));
    assert(!ValidKey("Tinker/Invention"));
    assert(!ValidKey("tinker invention"));
    assert(!ValidKey("tinker'; DROP"));
    assert(!ValidKey(std::string(97, 'a')));

    // The talents column: bad pieces are left out, an entry named twice keeps its highest rank.
    std::vector<Talent> const parsed = ParseTalents("2609:1,5979:2,,x:1,7:0,0:3,5979:1,12:,:4,31:2");
    assert(parsed.size() == 3);
    assert(parsed[0].EntryId == 2609 && parsed[0].Rank == 1);
    assert(parsed[1].EntryId == 5979 && parsed[1].Rank == 2);
    assert(parsed[2].EntryId == 31 && parsed[2].Rank == 2);
    assert(ParseTalents("").empty());

    // Class tree entries cost AE, specialization tree entries TE.
    std::map<std::uint32_t, Entry> entries;
    auto const add = [&entries](std::uint32_t id, std::uint8_t maxRank, std::uint8_t ae, std::uint8_t te, std::uint8_t level)
    {
        Entry e;
        e.MaxRank = maxRank;
        e.AECost = ae;
        e.TECost = te;
        e.RequiredLevel = level;
        entries[id] = e;
    };
    add(1, 1, 1, 0, 10);   // class tree, level 10
    add(2, 2, 1, 0, 10);   // class tree, two ranks
    add(3, 1, 1, 0, 30);   // class tree, level 30
    add(4, 1, 0, 1, 11);   // specialization tree
    add(5, 1, 0, 1, 11);   // specialization tree, needs entry 4
    entries[5].Required[0] = 4;
    add(6, 1, 0, 1, 11);   // specialization tree, wants 5 points spent in it first: the build never has them
    entries[6].TabTE = 5;
    add(7, 1, 0, 0, 20);   // a free choice
    EntryLookup const lookup = [&entries](std::uint32_t id, Entry& out)
    {
        auto const found = entries.find(id);
        if (found == entries.end())
            return false;
        out = found->second;
        return true;
    };
    auto const rankOf = [](std::vector<Talent> const& taken, std::uint32_t id) -> int
    {
        for (Talent const& t : taken)
            if (t.EntryId == id)
                return t.Rank;
        return 0;
    };

    // Written in no order of levels, with an entry the server does not have (99) and a rank over the most (2:5).
    std::vector<Talent> const build = { {3, 1}, {6, 1}, {5, 1}, {99, 1}, {2, 5}, {7, 1}, {4, 1}, {1, 1} };

    // Level 9: nothing is open yet.
    assert(RanksAtLevel(build, lookup, 9, 0, 0).empty());

    // Level 12: two class points, one specialization point. The lowest levels first, never above the bot's level.
    std::vector<Talent> at12 = RanksAtLevel(build, lookup, 12, 2, 1);
    assert(rankOf(at12, 2) + rankOf(at12, 1) == 2);
    assert(rankOf(at12, 3) == 0);          // level 30
    assert(rankOf(at12, 7) == 0);          // level 20
    assert(rankOf(at12, 4) == 1);          // before entry 5, which needs it
    assert(rankOf(at12, 5) == 0 && rankOf(at12, 6) == 0);
    assert(rankOf(at12, 99) == 0);

    // The cap: the whole build as written, the gate of entry 6 notwithstanding, the rank of entry 2 at its most.
    std::vector<Talent> const at60 = RanksAtLevel(build, lookup, 60, 26, 25);
    assert(rankOf(at60, 1) == 1 && rankOf(at60, 2) == 2 && rankOf(at60, 3) == 1);
    assert(rankOf(at60, 4) == 1 && rankOf(at60, 5) == 1 && rankOf(at60, 6) == 1 && rankOf(at60, 7) == 1);
    assert(at60.size() == 7);
    // Entry 4 is taken before entry 5, which needs it.
    std::size_t at4 = 0, at5 = 0;
    for (std::size_t i = 0; i < at60.size(); ++i)
    {
        if (at60[i].EntryId == 4)
            at4 = i;
        if (at60[i].EntryId == 5)
            at5 = i;
    }
    assert(at4 < at5);

    // Never more points than the level pays for.
    std::vector<Talent> const poor = RanksAtLevel(build, lookup, 60, 1, 0);
    int classPoints = 0;
    for (Talent const& t : poor)
        classPoints += t.Rank * entries[t.EntryId].AECost;
    assert(classPoints == 1);
    assert(rankOf(poor, 4) == 0 && rankOf(poor, 7) == 1);

    // What GmPanel reads.
    assert(ListLine("tinker/invention/leveling", "Invention", "Leveling", "Ascension Sidekick leveling build", true) ==
           "> tinker/invention/leveling | Invention | Leveling | Ascension Sidekick leveling build");
    assert(ListLine("a/b/c", "B", "C", "D", false) == "  a/b/c | B | C | D");

    // A build given while the bot was offline, at its next login (emeria/coa-home-server#244).
    assert(PendingBuildAtLogin(true, true, 10, 10) == PendingAtLogin::Apply);
    assert(PendingBuildAtLogin(true, true, 60, 10) == PendingAtLogin::Apply);
    assert(PendingBuildAtLogin(true, true, 9, 10) == PendingAtLogin::WaitForLevel);
    assert(PendingBuildAtLogin(false, true, 60, 10) == PendingAtLogin::Drop);   // the key is gone from the table
    assert(PendingBuildAtLogin(true, false, 60, 10) == PendingAtLogin::Drop);   // another class's build
    assert(PendingBuildAtLogin(false, false, 5, 10) == PendingAtLogin::Drop);   // dropped under level 10 as well
    return 0;
}
