// Timing rules of the contested chest (emeria/coa-home-server#258): the phases, the one-minute warning, when bots may
// open it, the clock in the command answers, and the timer that starts one now and then.
#include "CoaContestedChestRules.h"

#include <cassert>

int main()
{
    using namespace CoaContestedChest;

    // No event.
    Times none;
    assert(PhaseAt(none, 1000) == Phase::None);

    // Started at 1000 with a 5 minute countdown and 20 minutes to open it.
    Times t = Schedule(1000, 5, 20);
    assert(t.opensAt == 1300 && t.endsAt == 2500);
    assert(PhaseAt(t, 1000) == Phase::Countdown);
    assert(PhaseAt(t, 1299) == Phase::Countdown);
    assert(PhaseAt(t, 1300) == Phase::Open);
    assert(PhaseAt(t, 2499) == Phase::Open);
    assert(PhaseAt(t, 2500) == Phase::Over);

    // Opened at 1400: the bots stay a minute, then it is over, even past the end time.
    t.wonAt = 1400;
    assert(PhaseAt(t, 1400) == Phase::Won);
    assert(PhaseAt(t, 1459) == Phase::Won);
    assert(PhaseAt(t, 1460) == Phase::Over);
    Times late = Schedule(1000, 5, 20);
    late.wonAt = 2490;
    assert(PhaseAt(late, 2520) == Phase::Won);

    // No time to open it is one minute, not none.
    assert(Schedule(0, 5, 0).endsAt == 360);
    // No countdown: open at once.
    Times now = Schedule(1000, 0, 20);
    assert(PhaseAt(now, 1000) == Phase::Open);

    // The one-minute warning comes once, on the tick that passes the mark.
    Times w = Schedule(1000, 5, 20);
    assert(!OneMinuteWarning(w, 1230, 1235));
    assert(OneMinuteWarning(w, 1235, 1240));
    assert(!OneMinuteWarning(w, 1240, 1245));
    // A countdown of one minute or less has no warning (the start already says it).
    Times shortOne = Schedule(1000, 1, 20);
    assert(!OneMinuteWarning(shortOne, 999, 1000));
    assert(!OneMinuteWarning(shortOne, 1000, 1005));

    // Bots wait for the players' head start.
    assert(!BotsMayOpen(w, 1299, 60));
    assert(!BotsMayOpen(w, 1359, 60));
    assert(BotsMayOpen(w, 1360, 60));
    assert(BotsMayOpen(w, 1300, 0));
    w.wonAt = 1400;
    assert(!BotsMayOpen(w, 1410, 60));

    // The clock.
    assert(Clock(252) == "4m 12s");
    assert(Clock(245) == "4m 05s");
    assert(Clock(45) == "45s");
    assert(Clock(5) == "5s");
    assert(Clock(60) == "1m 00s");
    assert(Clock(-3) == "0s");

    // The timer: between low and high, and sane when the setting is odd.
    assert(NextAutoMinutes(120, 240, 0) == 120);
    assert(NextAutoMinutes(120, 240, 1000) == 240);
    assert(NextAutoMinutes(120, 240, 500) == 180);
    assert(NextAutoMinutes(0, 0, 500) == 1);
    assert(NextAutoMinutes(300, 100, 700) == 300);
    assert(NextAutoMinutes(10, 20, 5000) == 20);
    return 0;
}
