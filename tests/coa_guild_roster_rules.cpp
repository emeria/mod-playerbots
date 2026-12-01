#include "CoaGuildRosterRules.h"

#include <cassert>
#include <map>
#include <string>
#include <vector>

// The cases of Select-TribeRoster in coa-home-server's tests\Guild.Tests.ps1, which this rule replaces (#255).
using namespace CoaGuildRosterRules;

namespace
{
Bot Member(uint32_t guid, uint8_t cls, std::string build = "", int rank = 2, bool permanent = false)
{
    Bot bot;
    bot.guid = guid;
    bot.cls = cls;
    bot.level = 30;
    bot.rank = rank;
    bot.permanent = permanent;
    bot.build = build;
    return bot;
}

Bot Free(uint32_t guid, uint8_t cls, uint32_t level = 30, bool online = true)
{
    Bot bot;
    bot.guid = guid;
    bot.cls = cls;
    bot.level = level;
    bot.online = online;
    return bot;
}

std::string Text(std::vector<Row> const& rows, bool action = true, bool build = true)
{
    std::string text;
    for (Row const& row : rows)
    {
        if (!text.empty())
            text += "|";
        text += std::to_string(row.guid);
        if (action)
            text += std::string(" ") + ActionName(row.action);
        if (build)
            text += " " + row.build;
    }
    return text;
}

// The rows that stay, read again as the guild's members.
std::vector<Bot> Again(std::vector<Row> const& rows, std::vector<Bot> const& before)
{
    std::vector<Bot> members;
    for (Row const& row : rows)
    {
        if (row.action == Action::Remove)
            continue;
        Bot bot = Member(row.guid, row.cls, row.build);
        for (Bot const& was : before)
            if (was.guid == row.guid)
            {
                bot.rank = was.rank;
                bot.permanent = was.permanent;
            }
        members.push_back(bot);
    }
    return members;
}

bool AllKept(std::vector<Row> const& rows)
{
    for (Row const& row : rows)
        if (row.action != Action::Keep)
            return false;
    return true;
}
}  // namespace

int main()
{
    std::vector<Build> const builds = {{"a/lvl", 12, "Leveling"},
                                       {"a/bg", 12, "Battlegrounds"},
                                       {"b/lvl", 13, "Leveling"},
                                       {"b/raid", 13, "Raid"},
                                       {"c/lvl", 14, "Leveling"}};
    std::vector<std::string> const pvp = {"Battleground", "Arena"};

    // No two members with the same class and build while an unused one can be taken.
    std::vector<Bot> const members = {
        Member(5, 12, "a/lvl"),         // keeps its build
        Member(3, 12, "", 0, true),     // the leader, read first: the preferred build of its class
        Member(6, 12, "a/lvl"),         // the same class and build as 5, and the class has none left
        Member(7, 13, "zzz"),           // a build that is not in the table: a new one
        Member(8, 99, "", 1, true),     // a permanent officer of a class without builds stays
    };
    std::vector<Bot> const pool = {Free(20, 13, 40, false), Free(21, 13, 20), Free(22, 14, 30),
                                   Free(23, 14, 60),        Free(24, 14, 5),  Free(25, 12)};
    std::vector<Row> const roster = Select(members, pool, builds, 6, pvp);
    assert(Text(roster) == "3 build a/bg|8 keep |5 keep a/lvl|6 remove |7 build b/lvl|23 invite c/lvl|21 invite b/raid");
    std::map<std::string, int> given;
    uint32_t staying = 0;
    for (Row const& row : roster)
        if (row.action != Action::Remove)
        {
            ++staying;
            if (!row.build.empty())
                assert(++given[row.build] == 1);  // no build is given twice
        }
    assert(staying == 6);  // filled to the size

    // The picked roster, read again as the guild's members, changes nothing.
    assert(AllKept(Select(Again(roster, members), pool, builds, 6, pvp)));

    // Repeats (#226): a class and build repeats only once no candidate can take an unused one.
    std::vector<Row> const shortRoster = Select({}, pool, builds, 30);
    assert(Text(shortRoster, false) == "23 c/lvl|25 a/bg|21 b/lvl|20 b/raid|22 c/lvl|24 c/lvl");
    assert(shortRoster.size() == 6);  // it stops when the candidates run out
    assert(AllKept(Select(Again(shortRoster, {}), {}, builds, 30)));

    std::vector<Row> const even = Select({}, {Free(40, 12), Free(41, 12), Free(42, 12), Free(43, 12), Free(44, 12)}, builds, 5);
    assert(Text(even, false) == "40 a/bg|41 a/lvl|42 a/bg|43 a/lvl|44 a/bg");  // the least used build of the class

    std::vector<Row> const spread =
        Select({}, {Free(50, 12), Free(51, 12), Free(52, 12), Free(53, 12), Free(54, 14), Free(55, 14)}, builds, 6);
    std::map<std::string, int> spreadCount;
    for (Row const& row : spread)
        ++spreadCount[row.build];
    assert(spreadCount.size() == 3 && spreadCount["a/bg"] == 2 && spreadCount["a/lvl"] == 2 && spreadCount["c/lvl"] == 2);

    std::vector<Bot> const twins = {Member(60, 12, "a/lvl"), Member(61, 12, "a/lvl"), Member(62, 12, "a/lvl")};
    // A member with a taken pair takes an unused one, else keeps its repeat while there is room.
    assert(Text(Select(twins, {Free(63, 12)}, builds, 30)) == "60 keep a/lvl|61 build a/bg|62 keep a/lvl|63 invite a/bg");
    // An unused pair beats a repeat when the guild is full.
    assert(Text(Select(twins, {Free(64, 13)}, builds, 3), true, false) == "60 keep|61 build|62 remove|64 invite");

    // A bot under level 10 may join, unless a lowest level is asked for.
    std::vector<Bot> const low = {Free(30, 14, 5), Free(31, 14, 4)};
    assert(Text(Select({}, low, builds, 30), false, false) == "30|31");
    assert(Select({}, low, builds, 30, {}, 10).empty());

    // With no candidates and a size the members already fill, nothing changes.
    assert(Select({}, {}, builds, 0).empty());
    assert(Prefers("Arena Burst", pvp) && Prefers("battlegrounds", pvp) && !Prefers("Raid", pvp) && !Prefers("Raid", {}));
    return 0;
}
