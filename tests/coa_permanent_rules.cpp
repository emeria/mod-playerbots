#include "CoaPermanentRules.h"

#include <cassert>

int main()
{
    using namespace CoaPermanentRules;

    assert(ParseRole("leader") == Role::Leader && ParseRole("officer") == Role::Officer);
    assert(ParseRole("member") == Role::Member && ParseRole("boss") == Role::None);
    assert(ParseRole(RoleName(Role::Officer)) == Role::Officer);
    assert(ParseTheme("raid") == Theme::Raid && ParseTheme("pvp") == Theme::Pvp && ParseTheme("") == Theme::None);
    assert(ParseTheme(ThemeName(Theme::Merchant)) == Theme::Merchant);

    // A guild name with spaces is quoted.
    std::vector<std::string> const words = Words("set \"Iron Ledger\"  merchant 1");
    assert(words.size() == 4 && words[1] == "Iron Ledger" && words[2] == "merchant" && words[3] == "1");
    assert(Words("").empty() && Words("   ").empty());
    assert(Words("list").size() == 1);

    // "rndbot init" with no name runs on every bot but the permanent ones.
    assert(ProtectedCommand("init") && ProtectedCommand("levelup") && ProtectedCommand("teleport"));
    assert(!ProtectedCommand("revive") && !ProtectedCommand("grind"));
    Target const all = ParseTarget("");
    assert(all.name == "%" && !all.named && !all.forced);
    assert(MayRun(true, false, all) && !MayRun(true, true, all));
    assert(MayRun(false, true, all));

    // Naming a permanent bot isn't enough: the word "force" is needed too.
    Target const named = ParseTarget("Thrain");
    assert(named.name == "Thrain" && named.named && !named.forced);
    assert(!MayRun(true, true, named) && MayRun(true, false, named));
    Target const forced = ParseTarget("force Thrain");
    assert(forced.name == "Thrain" && forced.named && forced.forced);
    assert(MayRun(true, true, forced));
    // "force" alone is a bot's name, and "force %" still names nobody.
    assert(ParseTarget("force").name == "force" && !ParseTarget("force").forced);
    assert(!MayRun(true, true, ParseTarget("force %")));

    // A raid guild takes bots at the top level, or its own range when it has one.
    assert(FitsTheme(Theme::Raid, 60, 0, 0, 60, 0) && !FitsTheme(Theme::Raid, 59, 0, 0, 60, 0));
    assert(FitsTheme(Theme::Raid, 58, 55, 60, 60, 0) && !FitsTheme(Theme::Raid, 54, 55, 60, 60, 0));
    // A leveling guild keeps to its level range.
    assert(FitsTheme(Theme::Leveling, 12, 1, 30, 60, 0) && !FitsTheme(Theme::Leveling, 31, 1, 30, 60, 0));
    // A merchant guild wants two professions.
    assert(FitsTheme(Theme::Merchant, 20, 0, 0, 60, 2) && !FitsTheme(Theme::Merchant, 20, 0, 0, 60, 1));
    // A PvP guild takes the top of a battleground bracket.
    assert(FitsTheme(Theme::Pvp, 19, 0, 0, 60, 0) && FitsTheme(Theme::Pvp, 60, 0, 0, 60, 0));
    assert(!FitsTheme(Theme::Pvp, 23, 0, 0, 60, 0));
    assert(!FitsTheme(Theme::None, 60, 0, 0, 60, 2));

    // Random bots are kept out of a themed guild unless it is open to them and they fit.
    assert(MayAssign(false, false, false));
    assert(!MayAssign(true, false, true) && !MayAssign(true, true, false) && MayAssign(true, true, true));

    assert(KeepsOnline(Role::Leader, true) && KeepsOnline(Role::Officer, true));
    assert(!KeepsOnline(Role::Member, true) && !KeepsOnline(Role::Leader, false) && !KeepsOnline(Role::None, true));

    return 0;
}
