// Rules of ".coaworld event schedule" (emeria/coa-home-server#260): the named events, the command's words, the date
// and time, and when a row starts or stops its events.
#include "CoaEventScheduleRules.h"

#include <cassert>

int main()
{
    using namespace CoaEventSchedule;

    // Named events, however they are written.
    assert(FindGroup("darkmoon-elwynn") && FindGroup("darkmoon-elwynn")->events == std::vector<uint16_t>{ 4 });
    assert(FindGroup("Kalu'ak Fishing Derby") == FindGroup("kaluak-fishing"));
    assert((FindGroup("Stranglethorn Fishing")->events == std::vector<uint16_t>{ 14, 62, 15, 90 }));
    assert(!FindGroup("darkmoon"));
    assert(!FindGroup(""));

    // Date and time.
    std::tm t{};
    assert(ParseWhen("2026-12-01", "18:30", t));
    assert(t.tm_year == 126 && t.tm_mon == 11 && t.tm_mday == 1 && t.tm_hour == 18 && t.tm_min == 30);
    assert(ParseWhen("2026-12-01", "8:05", t) && t.tm_hour == 8 && t.tm_min == 5);
    assert(ParseWhen("2028-02-29", "00:00", t));
    assert(!ParseWhen("2026-02-29", "00:00", t));
    assert(!ParseWhen("2026-13-01", "00:00", t));
    assert(!ParseWhen("2026-12-01", "24:00", t));
    assert(!ParseWhen("2026-12-01", "18:3", t));
    assert(!ParseWhen("2026/12/01", "18:30", t));

    // The words: a name with spaces, an id, a length.
    Request r;
    assert(ParseRequest("darkmoon elwynn 2026-12-01 18:30", r));
    assert(r.target == "darkmoon elwynn" && r.date == "2026-12-01" && r.time == "18:30" && r.lengthMinutes == 0);
    assert(ParseRequest("  15 2026-12-01 18:30  120 ", r) && r.target == "15" && r.lengthMinutes == 120);
    assert(!ParseRequest("2026-12-01 18:30", r));            // no event
    assert(!ParseRequest("15 2026-12-01", r));                // no time
    assert(!ParseRequest("15 2026-12-01 18:30 0", r));        // a length of 0
    assert(!ParseRequest("15 2026-12-01 18:30 2h", r));       // not minutes
    assert(!ParseRequest("15 2026-12-01 18:30 60 more", r));  // too many words

    // Ids as kept in the table.
    assert(EventsText({ 14, 62, 15, 90 }) == "14,62,15,90");
    assert((ParseEvents("14, 62,15,90") == std::vector<uint16_t>{ 14, 62, 15, 90 }));
    assert((ParseEvents("4,,x,0,70000") == std::vector<uint16_t>{ 4 }));

    // When a row is due. Start at 1000.
    assert(DueAt(1000, 0, false, 999) == Due::Wait);
    assert(DueAt(1000, 0, false, 1000) == Due::Start);
    // Missed while the server was down: still starts within a day, then not at all.
    assert(DueAt(1000, 0, false, 1000 + LATE_START_LIMIT) == Due::Start);
    assert(DueAt(1000, 0, false, 1001 + LATE_START_LIMIT) == Due::Drop);
    // With 10 minutes: starts once, waits, stops at the end.
    assert(DueAt(1000, 10, false, 1000) == Due::Start);
    assert(DueAt(1000, 10, true, 1599) == Due::Wait);
    assert(DueAt(1000, 10, true, 1600) == Due::Stop);
    // A restart inside the window starts the events again; one after it only stops them.
    assert(DueAt(1000, 10, false, 1300) == Due::Start);
    assert(DueAt(1000, 10, false, 5000) == Due::Stop);
    return 0;
}
