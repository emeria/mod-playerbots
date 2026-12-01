/*
 * Game events set for a later time (emeria/coa-home-server#260): ".coaworld event schedule". The named events the
 * GmPanel lists (Darkmoon Faire by place, the fishing tournaments), the command's words, and when a schedule row starts
 * or stops its events. No server types, so tests/coa_event_schedule_rules.cpp can check it on its own.
 */

#ifndef _PLAYERBOT_COA_EVENT_SCHEDULE_RULES_H
#define _PLAYERBOT_COA_EVENT_SCHEDULE_RULES_H

#include <cctype>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

namespace CoaEventSchedule
{
    // A schedule without a length whose start went by while the server was down still starts, up to this late.
    constexpr int64_t LATE_START_LIMIT = 24 * 3600;
    constexpr uint32_t MAX_LENGTH_MINUTES = 60 * 24 * 30;

    struct Group
    {
        char const* key;
        char const* name;
        std::vector<uint16_t> events;  // started in this order, stopped in the reverse order
    };

    inline std::vector<Group> const& Groups()
    {
        static std::vector<Group> const groups = {
            { "darkmoon-elwynn", "Darkmoon Faire (Elwynn Forest)", { 4 } },
            { "darkmoon-mulgore", "Darkmoon Faire (Mulgore)", { 5 } },
            { "darkmoon-terokkar", "Darkmoon Faire (Terokkar Forest)", { 3 } },
            { "stranglethorn-fishing", "Stranglethorn Fishing Extravaganza", { 14, 62, 15, 90 } },
            { "kaluak-fishing", "Kalu'ak Fishing Derby", { 63, 64 } },
        };
        return groups;
    }

    // Lower case letters and digits only: "Kalu'ak Fishing" and "kaluak-fishing" read the same.
    inline std::string Normalize(std::string const& text)
    {
        std::string out;
        for (unsigned char c : text)
            if (std::isalnum(c))
                out += char(std::tolower(c));
        return out;
    }

    inline Group const* FindGroup(std::string const& text)
    {
        std::string const wanted = Normalize(text);
        if (wanted.empty())
            return nullptr;
        for (Group const& group : Groups())
            if (Normalize(group.key) == wanted || Normalize(group.name) == wanted)
                return &group;
        return nullptr;
    }

    inline bool AllDigits(std::string const& text)
    {
        if (text.empty())
            return false;
        for (unsigned char c : text)
            if (!std::isdigit(c))
                return false;
        return true;
    }

    // "2026-12-01" and "18:30" (24 hour clock) into a local time for mktime. False when either is not a real date
    // or time.
    inline bool ParseWhen(std::string const& date, std::string const& time, std::tm& out)
    {
        if (date.size() != 10 || date[4] != '-' || date[7] != '-' || time.size() < 4 || time.size() > 5)
            return false;
        std::string const y = date.substr(0, 4), mo = date.substr(5, 2), d = date.substr(8, 2);
        size_t const colon = time.find(':');
        if (colon == std::string::npos || colon == 0 || time.size() - colon != 3)
            return false;
        std::string const h = time.substr(0, colon), mi = time.substr(colon + 1);
        if (!AllDigits(y) || !AllDigits(mo) || !AllDigits(d) || !AllDigits(h) || !AllDigits(mi))
            return false;
        int const year = std::stoi(y), month = std::stoi(mo), day = std::stoi(d), hour = std::stoi(h),
                  minute = std::stoi(mi);
        if (year < 2000 || year > 2100 || month < 1 || month > 12 || day < 1 || hour > 23 || minute > 59)
            return false;
        static int const days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        bool const leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
        if (day > days[month - 1] + (month == 2 && leap ? 1 : 0))
            return false;
        out = std::tm{};
        out.tm_year = year - 1900;
        out.tm_mon = month - 1;
        out.tm_mday = day;
        out.tm_hour = hour;
        out.tm_min = minute;
        out.tm_isdst = -1;
        return true;
    }

    // The words after "schedule" for a new schedule: <id|name> <yyyy-mm-dd> <hh:mm> [length in minutes]. The name may
    // have spaces, so the date is found first and everything before it is the event.
    struct Request
    {
        std::string target;
        std::string date;
        std::string time;
        uint32_t lengthMinutes = 0;
    };

    inline std::vector<std::string> Words(std::string const& text)
    {
        std::vector<std::string> words;
        std::string word;
        for (char c : text)
        {
            if (std::isspace(static_cast<unsigned char>(c)))
            {
                if (!word.empty())
                    words.push_back(word);
                word.clear();
            }
            else
                word += c;
        }
        if (!word.empty())
            words.push_back(word);
        return words;
    }

    inline bool ParseRequest(std::string const& text, Request& out)
    {
        std::vector<std::string> const words = Words(text);
        size_t date = words.size();
        for (size_t i = 1; i < words.size(); ++i)
            if (words[i].size() == 10 && words[i][4] == '-' && words[i][7] == '-')
            {
                date = i;
                break;
            }
        if (date + 1 >= words.size() || words.size() > date + 3)
            return false;
        out = Request{};
        for (size_t i = 0; i < date; ++i)
            out.target += (i ? " " : "") + words[i];
        out.date = words[date];
        out.time = words[date + 1];
        if (words.size() == date + 3)
        {
            if (!AllDigits(words[date + 2]) || words[date + 2].size() > 6)
                return false;
            out.lengthMinutes = uint32_t(std::stoul(words[date + 2]));
            if (out.lengthMinutes == 0 || out.lengthMinutes > MAX_LENGTH_MINUTES)
                return false;
        }
        return true;
    }

    // Event ids as kept in the table: "14,62,15,90".
    inline std::string EventsText(std::vector<uint16_t> const& events)
    {
        std::string out;
        for (uint16_t id : events)
            out += (out.empty() ? "" : ",") + std::to_string(id);
        return out;
    }

    inline std::vector<uint16_t> ParseEvents(std::string const& text)
    {
        std::vector<uint16_t> events;
        std::string part;
        for (size_t i = 0; i <= text.size(); ++i)
        {
            if (i == text.size() || text[i] == ',')
            {
                if (AllDigits(part) && part.size() <= 5)
                {
                    unsigned long const id = std::stoul(part);
                    if (id > 0 && id <= 0xFFFF)
                        events.push_back(uint16_t(id));
                }
                part.clear();
            }
            else if (!std::isspace(static_cast<unsigned char>(text[i])))
                part += text[i];
        }
        return events;
    }

    enum class Due
    {
        Wait,   // not yet, or started and running until its end
        Start,  // start its events now (a row without a length is then done)
        Stop,   // its length is over: stop its events, the row is done
        Drop,   // a start without a length missed by more than LATE_START_LIMIT: the row is done, nothing starts
    };

    // startedThisRun: this server run already started the row. After a restart it is false again, so a row whose
    // window is still open starts its events again (the core does not keep a GM start over a restart).
    inline Due DueAt(int64_t startAt, uint32_t lengthMinutes, bool startedThisRun, int64_t now)
    {
        if (now < startAt)
            return Due::Wait;
        if (lengthMinutes == 0)
            return now - startAt > LATE_START_LIMIT ? Due::Drop : Due::Start;
        if (now >= startAt + int64_t(lengthMinutes) * 60)
            return Due::Stop;
        return startedThisRun ? Due::Wait : Due::Start;
    }
}

#endif
