/*
 * Game events set for a later time (emeria/coa-home-server#260), for the GmPanel Events tab.
 *
 *  .coaworld event schedule <id|name> <yyyy-mm-dd> <hh:mm> [length in minutes]
 *  .coaworld event schedule list
 *  .coaworld event schedule cancel <n>
 *
 * The name is one of the named events in CoaEventScheduleRules.h (a Darkmoon Faire by place, a fishing tournament: all
 * its ids, in order) or part of an event's description in game_event. The time is the server's local time. At the
 * start the module starts the events as ".event start" does; with a length it stops them at the end. The rows are kept
 * in playerbots_coa_event_schedule, so a schedule survives a restart, and a row whose time window is still open starts
 * its events again after one (the core forgets a GM start at a restart).
 */

#include "CoaEventScheduleRules.h"

#include "Chat.h"
#include "ChatCommand.h"
#include "DatabaseEnv.h"
#include "GameEventMgr.h"
#include "GameTime.h"
#include "Log.h"
#include "Playerbots.h"
#include "ScriptMgr.h"
#include "StringFormat.h"
#include "Timer.h"

#include <algorithm>
#include <set>
#include <vector>

using namespace Acore::ChatCommands;
using namespace CoaEventSchedule;

namespace
{
    constexpr uint32 CHECK_EVERY_MS = 5 * IN_MILLISECONDS;
    constexpr size_t MAX_ROWS = 50;

    struct Row
    {
        uint32 id = 0;
        std::vector<uint16> events;
        std::string label;
        int64 startAt = 0;
        uint32 lengthMinutes = 0;
    };

    std::vector<Row> g_rows;
    std::set<uint32> g_startedThisRun;
    uint32 g_nextId = 1;

    std::string WhenText(int64 at)
    {
        std::tm const t = Acore::Time::TimeBreakdown(time_t(at));
        return Acore::StringFormat("{:04}-{:02}-{:02} {:02}:{:02}", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
                                   t.tm_hour, t.tm_min);
    }

    bool IsRealEvent(uint32 id)
    {
        GameEventMgr::GameEventDataMap const& events = sGameEventMgr->GetEventMap();
        return id > 0 && id < events.size() && events[id].isValid();
    }

    std::string Describe(uint16 id)
    {
        return IsRealEvent(id) ? sGameEventMgr->GetEventMap()[id].Description : "event " + std::to_string(id);
    }

    void Load()
    {
        g_rows.clear();
        g_nextId = 1;
        QueryResult result = PlayerbotsDatabase.Query("SELECT id, events, label, start_time, length_minutes "
                                                      "FROM playerbots_coa_event_schedule ORDER BY start_time");
        if (!result)
            return;
        do
        {
            Field* fields = result->Fetch();
            Row row;
            row.id = fields[0].Get<uint32>();
            row.events = ParseEvents(fields[1].Get<std::string>());
            row.label = fields[2].Get<std::string>();
            row.startAt = fields[3].Get<int64>();
            row.lengthMinutes = fields[4].Get<uint32>();
            g_nextId = std::max(g_nextId, row.id + 1);
            if (!row.events.empty())
                g_rows.push_back(row);
        } while (result->NextRow());
        LOG_INFO("playerbots", "coa: {} game event schedule(s) loaded", g_rows.size());
    }

    void Forget(uint32 id)
    {
        PlayerbotsDatabase.Execute("DELETE FROM playerbots_coa_event_schedule WHERE id = {}", id);
        g_startedThisRun.erase(id);
    }

    void StartEvents(Row const& row)
    {
        for (uint16 id : row.events)
            if (IsRealEvent(id) && !sGameEventMgr->IsActiveEvent(id))
                sGameEventMgr->StartEvent(id, true);
        LOG_INFO("playerbots", "coa: scheduled event #{} {} ({}) started", row.id, row.label, EventsText(row.events));
    }

    void StopEvents(Row const& row)
    {
        for (auto itr = row.events.rbegin(); itr != row.events.rend(); ++itr)
            if (IsRealEvent(*itr) && sGameEventMgr->IsActiveEvent(*itr))
                sGameEventMgr->StopEvent(*itr, true);
        LOG_INFO("playerbots", "coa: scheduled event #{} {} ({}) stopped", row.id, row.label, EventsText(row.events));
    }

    void Check()
    {
        int64 const now = GameTime::GetGameTime().count();
        for (auto itr = g_rows.begin(); itr != g_rows.end();)
        {
            Row const& row = *itr;
            bool done = false;
            switch (DueAt(row.startAt, row.lengthMinutes, g_startedThisRun.contains(row.id), now))
            {
                case Due::Wait:
                    break;
                case Due::Start:
                    StartEvents(row);
                    g_startedThisRun.insert(row.id);
                    done = row.lengthMinutes == 0;
                    break;
                case Due::Stop:
                    StopEvents(row);
                    done = true;
                    break;
                case Due::Drop:
                    LOG_WARN("playerbots",
                             "coa: scheduled event #{} {} was due at {}, more than a day ago; not started", row.id,
                             row.label, WhenText(row.startAt));
                    done = true;
                    break;
            }
            if (done)
            {
                Forget(row.id);
                itr = g_rows.erase(itr);
            }
            else
                ++itr;
        }
    }

    // The event ids and label for the words before the date: an id, a named event, or part of one description.
    bool Resolve(ChatHandler* handler, std::string const& target, std::vector<uint16>& events, std::string& label)
    {
        if (AllDigits(target))
        {
            uint32 const id = target.size() <= 5 ? uint32(std::stoul(target)) : 0;
            if (!IsRealEvent(id))
            {
                handler->PSendSysMessage("No game event {}.", target);
                return false;
            }
            events = { uint16(id) };
            label = Describe(uint16(id));
            return true;
        }
        if (CoaEventSchedule::Group const* group = FindGroup(target))
        {
            events = group->events;
            label = group->name;
            return true;
        }

        std::string const wanted = Normalize(target);
        std::vector<uint16> matches;
        GameEventMgr::GameEventDataMap const& all = sGameEventMgr->GetEventMap();
        for (uint32 id = 1; id < all.size() && !wanted.empty(); ++id)
        {
            if (!all[id].isValid())
                continue;
            std::string const description = Normalize(all[id].Description);
            if (description == wanted)
            {
                matches = { uint16(id) };
                break;
            }
            if (description.find(wanted) != std::string::npos)
                matches.push_back(uint16(id));
        }
        if (matches.size() == 1)
        {
            events = matches;
            label = Describe(matches[0]);
            return true;
        }
        if (matches.empty())
        {
            handler->PSendSysMessage("No game event named like \"{}\".", target);
            return false;
        }
        handler->PSendSysMessage("{} events match \"{}\"; give the id:", matches.size(), target);
        for (size_t i = 0; i < matches.size() && i < 8; ++i)
            handler->PSendSysMessage("  {} {}", matches[i], Describe(matches[i]));
        return false;
    }

    bool Fail(ChatHandler* handler)
    {
        handler->SetSentErrorMessage(true);
        return false;
    }
}

class CoaWorldEventScheduleWorldScript : public WorldScript
{
public:
    CoaWorldEventScheduleWorldScript()
        : WorldScript("CoaWorldEventScheduleWorldScript", { WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE })
    {
    }

    void OnStartup() override
    {
        Load();
        Check();
    }

    void OnUpdate(uint32 diff) override
    {
        _timer += diff;
        if (_timer < CHECK_EVERY_MS)
            return;
        _timer = 0;
        Check();
    }

private:
    uint32 _timer = 0;
};

class CoaWorldEventScheduleCommandScript : public CommandScript
{
public:
    CoaWorldEventScheduleCommandScript() : CommandScript("CoaWorldEventScheduleCommandScript") { }

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable eventTable = {
            { "schedule", HandleSchedule, SEC_GAMEMASTER, Console::Yes },
        };
        static ChatCommandTable worldTable = {
            { "event", eventTable },
        };
        static ChatCommandTable commandTable = {
            { "coaworld", worldTable },
        };
        return commandTable;
    }

    static bool HandleSchedule(ChatHandler* handler, Optional<Tail> tail)
    {
        std::string const args = tail ? std::string(*tail) : std::string();
        std::vector<std::string> const words = Words(args);
        if (words.empty())
            return Usage(handler);
        std::string const first = Normalize(words[0]);
        if (first == "list" && words.size() == 1)
            return HandleList(handler);
        if (first == "cancel")
        {
            if (words.size() != 2 || !AllDigits(words[1]) || words[1].size() > 9)
                return Usage(handler);
            return HandleCancel(handler, uint32(std::stoul(words[1])));
        }

        Request request;
        if (!ParseRequest(args, request))
            return Usage(handler);
        std::tm when{};
        if (!ParseWhen(request.date, request.time, when))
        {
            handler->PSendSysMessage("Not a date and time: {} {} (yyyy-mm-dd hh:mm, 24 hour clock).", request.date,
                                     request.time);
            return Fail(handler);
        }
        int64 const startAt = int64(std::mktime(&when));
        int64 const now = GameTime::GetGameTime().count();
        if (startAt < now - MINUTE)
        {
            handler->PSendSysMessage("{} is past; the server's time is {}.", WhenText(startAt), WhenText(now));
            return Fail(handler);
        }
        if (g_rows.size() >= MAX_ROWS)
        {
            handler->PSendSysMessage("{} events are scheduled already; cancel one first.", g_rows.size());
            return Fail(handler);
        }

        Row row;
        if (!Resolve(handler, request.target, row.events, row.label))
            return Fail(handler);
        row.id = g_nextId++;
        row.startAt = startAt;
        row.lengthMinutes = request.lengthMinutes;
        std::string label = row.label;
        PlayerbotsDatabase.EscapeString(label);
        PlayerbotsDatabase.Execute(
            "INSERT INTO playerbots_coa_event_schedule (id, events, label, start_time, length_minutes) "
            "VALUES ({}, '{}', '{}', {}, {})",
            row.id, EventsText(row.events), label, row.startAt, row.lengthMinutes);
        g_rows.push_back(row);
        std::stable_sort(g_rows.begin(), g_rows.end(),
                         [](Row const& a, Row const& b) { return a.startAt < b.startAt; });
        LOG_INFO("playerbots", "coa: event #{} {} ({}) scheduled for {}{}", row.id, row.label, EventsText(row.events),
                 WhenText(row.startAt), row.lengthMinutes ? Acore::StringFormat(" for {} min", row.lengthMinutes) : "");
        handler->PSendSysMessage("Scheduled #{}: {}", row.id, Line(row));
        return true;
    }

private:
    static std::string Line(Row const& row)
    {
        std::string line =
            Acore::StringFormat("{} ({}) at {}", row.label, EventsText(row.events), WhenText(row.startAt));
        if (row.lengthMinutes)
            line += Acore::StringFormat(" for {} min", row.lengthMinutes);
        if (g_startedThisRun.contains(row.id))
            line += ", running";
        return line;
    }

    static bool HandleList(ChatHandler* handler)
    {
        if (g_rows.empty())
        {
            handler->SendSysMessage("No game events scheduled.");
            return true;
        }
        for (Row const& row : g_rows)
            handler->PSendSysMessage("#{} {}", row.id, Line(row));
        return true;
    }

    static bool HandleCancel(ChatHandler* handler, uint32 id)
    {
        auto itr = std::find_if(g_rows.begin(), g_rows.end(), [id](Row const& row) { return row.id == id; });
        if (itr == g_rows.end())
        {
            handler->PSendSysMessage("No scheduled event #{}.", id);
            return Fail(handler);
        }
        bool const running = g_startedThisRun.contains(id);
        handler->PSendSysMessage("Cancelled #{}: {}.{}", id, itr->label,
                                 running ? " Its events keep running; stop them with .event stop <id>." : "");
        LOG_INFO("playerbots", "coa: scheduled event #{} {} cancelled", id, itr->label);
        Forget(id);
        g_rows.erase(itr);
        return true;
    }

    static bool Usage(ChatHandler* handler)
    {
        handler->SendSysMessage("Usage: .coaworld event schedule <id|name> <yyyy-mm-dd> <hh:mm> [length in minutes], "
                                ".coaworld event schedule list, .coaworld event schedule cancel <n>");
        std::string names;
        for (CoaEventSchedule::Group const& group : Groups())
            names += (names.empty() ? "" : ", ") + std::string(group.key);
        handler->PSendSysMessage("Named events: {}.", names);
        return Fail(handler);
    }
};

void AddSC_coa_world_event_schedule()
{
    new CoaWorldEventScheduleWorldScript();
    new CoaWorldEventScheduleCommandScript();
}
