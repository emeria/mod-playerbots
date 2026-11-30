#include "CoaCainRules.h"

#include <cassert>

int main()
{
    using namespace CoaCainRules;

    // A bot guild of the player's side that takes the player's race and level.
    Pick open;
    open.exists = open.botLed = open.sameSide = open.raceAllowed = open.levelFits = open.hasPlace = true;
    assert(Check(open) == Refusal::None && Listed(open));

    // A guild a player leads is not his to open; the players' guild is.
    Pick players = open;
    players.botLed = false;
    assert(Check(players) == Refusal::NotListed && !Listed(players));
    players.home = true;
    assert(Check(players) == Refusal::None && Listed(players));

    // #184: a non-Murloc doesn't see a Murloc tribe, and a pick sent by hand is refused.
    Pick tribe = open;
    tribe.raceAllowed = false;
    assert(!Listed(tribe) && Check(tribe) == Refusal::Race);

    Pick other = open;
    other.sameSide = false;
    assert(!Listed(other) && Check(other) == Refusal::OtherSide);
    Pick level = open;
    level.levelFits = false;
    assert(!Listed(level) && Check(level) == Refusal::Level);
    Pick full = open;
    full.hasPlace = false;
    assert(!Listed(full) && Check(full) == Refusal::Full);
    Pick current = open;
    current.current = true;
    assert(!Listed(current) && Check(current) == Refusal::Current);
    assert(Check(Pick{}) == Refusal::Gone && !Listed(Pick{}));

    // A guild's leader sees the list, and is refused on the pick.
    Pick leader = open;
    leader.leadsOwn = true;
    assert(Listed(leader) && Check(leader) == Refusal::Leader);

    for (Refusal refusal : { Refusal::Gone, Refusal::NotListed, Refusal::Current, Refusal::OtherSide, Refusal::Race,
                             Refusal::Level, Refusal::Full, Refusal::Leader })
        assert(RefusalText(refusal)[0] != '\0');
    assert(RefusalText(Refusal::None)[0] == '\0');

    assert(ThemeText(Theme::Raid, 0, 0, "") == "raid guild");
    assert(ThemeText(Theme::Leveling, 1, 30, "") == "leveling guild, levels 1 to 30");
    assert(ThemeText(Theme::Leveling, 0, 0, "") == "leveling guild, levels 1 to 29");
    assert(ThemeText(Theme::Raid, 60, 0, "") == "raid guild, level 60 and up");
    assert(ThemeText(Theme::Pvp, 0, 0, "Murloc") == "PvP guild, Murloc only");
    assert(ThemeText(Theme::None, 1, 30, "Murloc").empty());

    assert(JoinLine("Golden Gate", "") == "Join Golden Gate");
    assert(JoinLine("Rogue Squadron", "PvP guild") == "Join Rogue Squadron (PvP guild)");
    assert(HomeLine("There Is No Cow Level") == "Go back to There Is No Cow Level");
    assert(ConfirmText("", "Golden Gate") == "Join Golden Gate?");
    assert(ConfirmText("White Tower", "Golden Gate") == "Leave White Tower and join Golden Gate?");

    Page const one = PageOf(13, 0);
    assert(one.first == 0 && one.lines == 13 && !one.more);
    Page const first = PageOf(PAGE_SIZE + 5, 0);
    assert(first.first == 0 && first.lines == PAGE_SIZE && first.more);
    Page const second = PageOf(PAGE_SIZE + 5, 1);
    assert(second.first == PAGE_SIZE && second.lines == 5 && !second.more);
    // A page past the end (sent by hand, or the list got shorter) is the first page.
    Page const past = PageOf(13, 7);
    assert(past.first == 0 && past.lines == 13 && !past.more);
    assert(PageOf(0, 0).lines == 0 && !PageOf(0, 0).more);

    return 0;
}
