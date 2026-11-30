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

    // #184: a race list is ids with anything between them; an id is taken once, and 0 or a number over 255 is not one.
    std::vector<uint8_t> const tribe = ParseRaces("30");
    assert(tribe.size() == 1 && tribe[0] == 30);
    std::vector<uint8_t> const two = ParseRaces(" 30, 31 ,30,0,999,");
    assert(two.size() == 2 && two[0] == 30 && two[1] == 31);
    assert(ParseRaces("").empty() && ParseRaces("none").empty());
    assert(RacesText(two) == "30,31" && RacesText({}).empty() && ParseRaces(RacesText(two)) == two);

    // No list: every race. A list: only those.
    assert(RaceAllowed({}, 1) && RaceAllowed(tribe, 30) && !RaceAllowed(tribe, 31) && !RaceAllowed(tribe, 1));
    assert(RaceAllowed(two, 31));

    // The line to a player names a race once, whatever the number of ids that carry the name.
    assert(RaceNamesText({"Murloc", "Murloc"}) == "Murloc" && RaceNamesText({"Orc", "", "Troll"}) == "Orc or Troll");
    assert(RaceNamesText({}).empty());

    // A guild with a size of its own is full at that size; 0 is no size.
    assert(HasRoom(29, 30) && !HasRoom(30, 30) && !HasRoom(31, 30) && HasRoom(500, 0));

    // A tribe takes a Murloc of any level, where the PvP theme alone wants the top of a bracket.
    assert(!FitsTheme(Theme::Pvp, 23, 0, 0, 60, 0));
    assert(FitsGuild(Theme::Pvp, tribe, 30, 23, 0, 0, 60, 0) && FitsGuild(Theme::Pvp, tribe, 30, 1, 0, 0, 60, 0));
    assert(!FitsGuild(Theme::Pvp, tribe, 31, 60, 0, 0, 60, 0) && !FitsGuild(Theme::Pvp, tribe, 1, 59, 0, 0, 60, 0));
    // Its own level range still holds, and a guild with no theme takes nobody.
    assert(FitsGuild(Theme::Pvp, tribe, 30, 20, 10, 40, 60, 0) && !FitsGuild(Theme::Pvp, tribe, 30, 9, 10, 40, 60, 0));
    assert(!FitsGuild(Theme::Pvp, tribe, 30, 41, 10, 40, 60, 0) && !FitsGuild(Theme::None, tribe, 30, 20, 0, 0, 60, 0));
    // Without a list a guild keeps to its theme.
    assert(FitsGuild(Theme::Pvp, {}, 1, 19, 0, 0, 60, 0) && !FitsGuild(Theme::Pvp, {}, 1, 23, 0, 0, 60, 0));
    assert(FitsGuild(Theme::Merchant, {}, 30, 20, 0, 0, 60, 2) && !FitsGuild(Theme::Merchant, {}, 30, 20, 0, 0, 60, 1));

    assert(KeepsOnline(Role::Leader, true) && KeepsOnline(Role::Officer, true));
    assert(!KeepsOnline(Role::Member, true) && !KeepsOnline(Role::Leader, false) && !KeepsOnline(Role::None, true));

    return 0;
}
