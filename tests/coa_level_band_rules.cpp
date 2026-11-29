#include "CoaLevelBandRules.h"

#include <cassert>

int main()
{
    using namespace CoaLevelBands;

    // The owner's setting: at least 40% at 1-20, at least 40% at 21-40, the rest anywhere up to the cap.
    std::vector<Band> const parsed = Parse("1-20:40,21-40:40");
    assert(parsed.size() == 2);
    assert(parsed[0].lower == 1 && parsed[0].upper == 20 && parsed[0].percent == 40);
    assert(parsed[1].lower == 21 && parsed[1].upper == 40 && parsed[1].percent == 40);

    // Bad pieces are dropped, shares stop at 100 in total, an empty setting means no bands.
    assert(Parse("").empty());
    assert(Parse("nonsense,5:10,20-10:30").empty());
    std::vector<Band> const capped = Parse("1-20:70,21-40:70,41-60:10");
    assert(capped.size() == 2 && capped[0].percent == 70 && capped[1].percent == 30);

    // Under a cap of 39 the second band ends at 39; under a cap of 15 only the first band is left.
    std::vector<Band> const at39 = Clamp(parsed, 1, 39);
    assert(at39.size() == 2 && at39[1].upper == 39);
    std::vector<Band> const at15 = Clamp(parsed, 1, 15);
    assert(at15.size() == 1 && at15[0].upper == 15);

    assert(BandOf(at39, 20) == 0 && BandOf(at39, 21) == 1 && BandOf(at39, 39) == 1 && BandOf(at39, 40) == -1);
    assert(Needed(at39[0], 520) == 208 && Needed(at39[0], 1) == 1);

    // Live on 29/11 after the cap went in: 520 online, 80 at 1-20 and 440 at 21-39. A level 35 bot logging in moves
    // down into 1-20, since its own band keeps far more than its 208.
    Move m = Decide(at39, {80, 440}, 520, 35, 39, 1);
    assert(m.move && m.lower == 1 && m.upper == 20);

    // Once both bands hold their share nobody moves, wherever the rest sits.
    assert(!Decide(at39, {208, 312}, 520, 35, 39, 1).move);
    assert(!Decide(at39, {250, 270}, 520, 10, 39, 1).move);

    // A band is never emptied below its own share to fill the other one.
    assert(!Decide(at39, {150, 208}, 520, 30, 39, 1).move);
    // One above its share may go.
    m = Decide(at39, {150, 209}, 520, 30, 39, 1);
    assert(m.move && m.lower == 1 && m.upper == 20);

    // Bots level up by playing: when 1-20 runs short, a bot from a full 21-39 refills it; the reverse too.
    m = Decide(at39, {300, 100}, 500, 12, 39, 1);
    assert(m.move && m.lower == 21 && m.upper == 39);

    // Above the cap a bot always moves: into the band furthest short, else anywhere up to the cap.
    m = Decide(at39, {80, 300}, 520, 60, 39, 1);
    assert(m.move && m.lower == 1 && m.upper == 20);
    m = Decide(at39, {250, 250}, 520, 60, 39, 1);
    assert(m.move && m.lower == 1 && m.upper == 39);

    // With a cap of 63 a level 50 bot is in no band (part of the free 20%): it moves only while a band is short.
    std::vector<Band> const at63 = Clamp(parsed, 1, 63);
    assert(BandOf(at63, 50) == -1);
    m = Decide(at63, {100, 250}, 520, 50, 63, 1);
    assert(m.move && m.lower == 1 && m.upper == 20);
    assert(!Decide(at63, {210, 210}, 520, 50, 63, 1).move);

    // A Death Knight (never below 55) can't fill bands that end under 55: it stays, or comes down to 55 from above
    // a lower cap.
    assert(!Decide(at63, {100, 100}, 520, 58, 63, 55).move);
    m = Decide(at39, {80, 300}, 520, 60, 39, 55);
    assert(m.move && m.lower == 55 && m.upper == 55);

    // The first bots of a start: one alone stays, the second of a band goes to the empty one.
    assert(!Decide(at39, {0, 1}, 1, 35, 39, 1).move);
    m = Decide(at39, {0, 2}, 2, 36, 39, 1);
    assert(m.move && m.lower == 1 && m.upper == 20);

    return 0;
}
