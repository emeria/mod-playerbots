#include "CoaSpecBalanceRules.h"

#include <cassert>

int main()
{
    using namespace CoaSpecBalance;
    std::array<bool, 3> const all = { true, true, true };

    // Brackets of ten levels: 10-19 together, 20 apart.
    assert(BracketOf(10, 10) == BracketOf(19, 10));
    assert(BracketOf(19, 10) != BracketOf(20, 10));
    assert(BracketOf(60, 0) == BracketOf(10, 0));

    // Targets: damage takes what tank and heal leave; an oversized sum is capped.
    assert((Targets(20, 20) == std::array<uint32_t, 3>{ 60, 20, 20 }));
    assert((Targets(70, 50) == std::array<uint32_t, 3>{ 0, 70, 30 }));

    // 100 bots, 90 damage, 5 tanks, 5 healers: tank and heal are both 15 short; the guid's role wins the tie.
    assert(PickRole({ 90, 5, 5 }, all, 20, 20, 10, 0) == 1);
    assert(PickRole({ 90, 5, 5 }, all, 20, 20, 10, 2) == 2);
    assert(PickRole({ 90, 5, 5 }, all, 20, 20, 10, 1) == 1);
    // Healers fewer than tanks: heal is picked whatever the guid says.
    assert(PickRole({ 80, 15, 5 }, all, 20, 20, 10, 1) == 2);
    // A class with no healing specialization takes the next role short.
    assert(PickRole({ 80, 15, 5 }, { true, true, false }, 20, 20, 10, 0) == 1);
    // A damage-only class stays damage.
    assert(PickRole({ 90, 5, 5 }, { true, false, false }, 20, 20, 10, 0) == 0);
    // Too few bots to judge: the guid's role.
    assert(PickRole({ 5, 0, 0 }, all, 20, 20, 10, 0) == 0);
    assert(PickRole({ 0, 0, 0 }, all, 20, 20, 0, 2) == 2);
    // Every role at or over its target: the guid's role.
    assert(PickRole({ 60, 20, 20 }, all, 20, 20, 10, 1) == 1);
    assert(PickRole({ 60, 20, 20 }, all, 20, 20, 10, 0) == 0);
    // Too many tanks and healers: damage is short.
    assert(PickRole({ 30, 35, 35 }, all, 20, 20, 10, 2) == 0);

    // Repeated picks converge on the targets: 300 new bots joining 100 damage bots end near 60/20/20.
    std::array<uint32_t, 3> counts = { 100, 0, 0 };
    for (uint32_t i = 0; i < 300; ++i)
        ++counts[PickRole(counts, all, 20, 20, 10, uint8_t(i % 3))];
    assert(counts[1] >= 78 && counts[1] <= 82);
    assert(counts[2] >= 78 && counts[2] <= 82);
    return 0;
}
