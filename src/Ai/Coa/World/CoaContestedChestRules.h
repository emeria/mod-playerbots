/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COACONTESTEDCHESTRULES_H
#define _PLAYERBOT_COACONTESTEDCHESTRULES_H

// CoA home (emeria/coa-home-server#258): the timing rules of the contested chest, kept free of the game so that
// tests/coa_contested_chest_rules.cpp can run them. The event itself is in CoaWorldChest.cpp.
//
// A chest appears at a spot both sides can reach. It stays shut for a countdown, then anyone may open it (the 8 s
// "Opening" cast, broken by a hit) until the time runs out. Once it is opened, the bots stay a little while before
// they go home.

#include <algorithm>
#include <cstdint>
#include <string>

namespace CoaContestedChest
{
enum class Phase
{
    None,       // no chest
    Countdown,  // the chest is there, shut
    Open,       // anyone may open it
    Won,        // someone opened it; the bots go home at the end
    Over,       // time is up, or the bots' minute after the win is over: the event ends
};

// All times in seconds (time_t). wonAt 0: not opened yet.
struct Times
{
    std::int64_t startedAt = 0;
    std::int64_t opensAt = 0;
    std::int64_t endsAt = 0;  // the chest goes if nobody opens it by then
    std::int64_t wonAt = 0;
};

// How long the bots stay around the chest once it is opened.
constexpr std::int64_t StaySeconds = 60;

inline Times Schedule(std::int64_t now, std::uint32_t countdownMinutes, std::uint32_t openMinutes)
{
    Times t;
    t.startedAt = now;
    t.opensAt = now + std::int64_t(countdownMinutes) * 60;
    t.endsAt = t.opensAt + std::int64_t(std::max<std::uint32_t>(1, openMinutes)) * 60;
    return t;
}

inline Phase PhaseAt(Times const& t, std::int64_t now)
{
    if (!t.startedAt)
        return Phase::None;
    if (t.wonAt)
        return now >= t.wonAt + StaySeconds ? Phase::Over : Phase::Won;
    if (now < t.opensAt)
        return Phase::Countdown;
    return now < t.endsAt ? Phase::Open : Phase::Over;
}

// The one-minute warning is due on this tick: it was more than a minute away on the last tick and is no longer.
inline bool OneMinuteWarning(Times const& t, std::int64_t lastTick, std::int64_t now)
{
    std::int64_t const mark = t.opensAt - 60;
    return mark > t.startedAt && lastTick < mark && now >= mark && now < t.opensAt;
}

// Bots try to open the chest only once players have had botDelaySeconds at it. botDelaySeconds 0: at once.
inline bool BotsMayOpen(Times const& t, std::int64_t now, std::uint32_t botDelaySeconds)
{
    return PhaseAt(t, now) == Phase::Open && now >= t.opensAt + std::int64_t(botDelaySeconds);
}

// "4m 05s", "45s"; under zero reads "0s".
inline std::string Clock(std::int64_t seconds)
{
    seconds = std::max<std::int64_t>(0, seconds);
    std::int64_t const m = seconds / 60;
    std::int64_t const s = seconds % 60;
    std::string const ss = (s < 10 && m ? "0" : "") + std::to_string(s) + "s";
    return m ? std::to_string(m) + "m " + ss : ss;
}

// The timer that starts a chest now and then: the minutes until the next one, from a roll in [0, 1000].
inline std::uint32_t NextAutoMinutes(std::uint32_t low, std::uint32_t high, std::uint32_t roll)
{
    low = std::max<std::uint32_t>(1, low);
    high = std::max(low, high);
    return low + (high - low) * std::min<std::uint32_t>(roll, 1000) / 1000;
}
}  // namespace CoaContestedChest

#endif
