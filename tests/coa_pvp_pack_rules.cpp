// Rules of the PvP guild theme and its packs (emeria/coa-home-server#185): the pack sizes setting, when a pack
// holds together, who is a straggler, and the battleground head start.
#include "CoaPvpPackRules.h"

#include <cassert>
#include <string>
#include <vector>

int main()
{
    using namespace CoaPvpPack;

    // The setting, by guild name.
    auto const packs = ParsePacks("Mrglglgl Marines:3-10; \"Rwlrwl Warband\" : 4 ;Bad:1-5;Worse:9-3;Huge:3-41;NoSizes:;:3-5;Guild: Of: Colons:2-2;x:abc");
    assert(packs.size() == 3);
    assert(RangeOf(packs, "Mrglglgl Marines").min == 3 && RangeOf(packs, "Mrglglgl Marines").max == 10);
    assert(RangeOf(packs, "  mrglglgl marines ").max == 10);           // case and spaces don't matter
    assert(RangeOf(packs, "Rwlrwl Warband").min == 4 && RangeOf(packs, "Rwlrwl Warband").max == 4);
    assert(RangeOf(packs, "Guild: Of: Colons").min == 2);                // the sizes come after the last colon
    assert(RangeOf(packs, "Rogue Squadron").max == 0);                   // a PvP guild with no pack size
    assert(RangeOf(packs, "Bad").max == 0 && RangeOf(packs, "Worse").max == 0 && RangeOf(packs, "Huge").max == 0);
    assert(ParsePacks("").empty());
    // Named twice: the last one counts.
    assert(RangeOf(ParsePacks("A:3-5;a:6-8"), "A").min == 6);

    Range const tribe = RangeOf(packs, "Mrglglgl Marines");
    Range const none;

    // A new pack asks for 3 to 10 members.
    for (std::uint32_t roll = 0; roll < 50; ++roll)
    {
        std::uint32_t const size = PackSize(tribe, roll);
        assert(size >= 3 && size <= 10);
    }
    assert(PackSize(tribe, 0) == 3 && PackSize(tribe, 7) == 10 && PackSize(tribe, 8) == 3);
    assert(PackSize(none, 5) == 0);

    // Fewer than the smallest pack is no pack; a guild with no size never has one.
    assert(HoldsTogether(3, tribe) && HoldsTogether(10, tribe));
    assert(!HoldsTogether(2, tribe) && !HoldsTogether(0, tribe));
    assert(!HoldsTogether(5, none));

    // A member far from its pack goes back to it.
    assert(Straggler(81.0f, 80.0f));
    assert(!Straggler(80.0f, 80.0f) && !Straggler(5.0f, 80.0f));
    assert(!Straggler(500.0f, 0.0f));   // regrouping off

    // Battlegrounds: the others wait the head start out.
    assert(!HeadStartOver(0, 20000) && !HeadStartOver(19999, 20000));
    assert(HeadStartOver(20000, 20000) && HeadStartOver(60000, 20000));
    assert(HeadStartOver(0, 0));
    return 0;
}
