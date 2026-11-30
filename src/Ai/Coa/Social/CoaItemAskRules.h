/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_COAITEMASKRULES_H
#define PLAYERBOTS_COAITEMASKRULES_H

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <string>
#include <unordered_map>
#include <vector>

// CoA Live item and quest answers (coa-home-server#123): a real player links an item or a quest and asks about it
// ("where do I find these", "any prereqs for this?", "best place to farm this"), and one bot answers from the
// server's own data, then takes the follow-ups ("what level are they?", "anything closer?") for 10 minutes.
// Pure rules: what a line asks, the topic kept per player, and the answer written from the facts.
// CoaItemAsk.cpp reads the facts, CoaLive.cpp hears the chat and plays the answer.
namespace CoaItemAsk
{
inline bool HasAny(std::string const& padded, std::initializer_list<char const*> words)
{
    for (char const* w : words)
        if (padded.find(w) != std::string::npos)
            return true;
    return false;
}

// ---------------------------------------------------------------- links

struct Link
{
    bool quest = false;
    uint32_t id = 0;
    bool operator==(Link const& o) const { return quest == o.quest && id == o.id; }
};

// The item and quest links of a chat line, in order: "|Hitem:2589:0:0|h[Linen Cloth]|h", "|Hquest:76:10|h[...]|h".
inline std::vector<Link> LinksOf(std::string const& msg)
{
    std::vector<Link> out;
    for (size_t at = msg.find("|H"); at != std::string::npos; at = msg.find("|H", at + 2))
    {
        Link link;
        size_t num = 0;
        if (msg.compare(at + 2, 5, "item:") == 0)
            num = at + 7;
        else if (msg.compare(at + 2, 6, "quest:") == 0)
        {
            link.quest = true;
            num = at + 8;
        }
        else
            continue;
        for (size_t digits = 0; num < msg.size() && msg[num] >= '0' && msg[num] <= '9' && digits < 9; ++num, ++digits)
            link.id = link.id * 10 + uint32_t(msg[num] - '0');
        if (link.id)
            out.push_back(link);
    }
    return out;
}

// The line without its links, so that the words of an item's name are not read as the question
// ("[Farmer's Broom] what is it for" asks what it is for, not where to farm).
inline std::string WithoutLinks(std::string const& msg)
{
    std::string out;
    for (size_t i = 0; i < msg.size();)
    {
        if (msg.compare(i, 2, "|H") == 0)
        {
            size_t const data = msg.find("|h", i + 2);
            size_t const name = data == std::string::npos ? data : msg.find("|h", data + 2);
            if (name == std::string::npos)
                break;
            i = name + 2;
            out += ' ';
        }
        else if (msg.compare(i, 2, "|c") == 0 && i + 10 <= msg.size())
            i += 10;
        else if (msg.compare(i, 2, "|r") == 0)
            i += 2;
        else
            out += msg[i++];
    }
    return out;
}

// ---------------------------------------------------------------- the question

enum class Kind : uint8_t
{
    None,
    Where,    // where it comes from
    Farm,     // the best place to farm it
    WhatFor,  // what it is for
    Prereqs,  // what a quest needs first
    Giver,    // who gives a quest, and where
    Level,    // the level of what was just named, or the level a quest needs
    Closer,   // another place
};

// What a line asks. normalized: CoaLive::NormalizeWhisper of the lowered line, links taken out.
inline Kind Ask(std::string const& n)
{
    if (HasAny(n, {" farm ", " farming ", " farmed ", " grind ", " best place ", " best spot ", " best way to get "}))
        return Kind::Farm;
    if (HasAny(n, {" closer ", " nearer ", " anywhere else ", " somewhere else ", " anything else ", " where else ",
                   " other place ", " other places ", " another place ", " other spot ", " another spot "}))
        return Kind::Closer;
    if (HasAny(n, {" prereq ", " prereqs ", " pre req ", " pre reqs ", " prerequisite ", " prerequisites ",
                   " requirement ", " requirements ", " required ", " need to do first ", " do first ",
                   " before this ", " before it ", " chain ", " unlock ", " cant accept ", " can t accept ",
                   " cant pick ", " can t pick ", " why cant i ", " why can t i ", " what do i need "}))
        return Kind::Prereqs;
    if (HasAny(n, {" who gives ", " who give ", " quest giver ", " who starts ", " where does it start ",
                   " where do i pick ", " where do i start ", " where to pick ", " who do i talk "}))
        return Kind::Giver;
    if (HasAny(n, {" what level ", " what lvl ", " which level ", " which lvl ", " how high ", " level req ",
                   " lvl req ", " min level ", " min lvl "}))
        return Kind::Level;
    if (HasAny(n, {" used for ", " use for ", " any use ", " useful ", " good for ", " what is it ", " what is this ",
                   " what is that ", " whats this ", " whats that ", " whats it ", " what s this ", " what s that ",
                   " what s it ", " what are these ", " what are those ", " worth keeping ", " what for ",
                   " for what "}) ||
        (HasAny(n, {" what ", " whats ", " wat ", " wats "}) && HasAny(n, {" for ", " do ", " does "})))
        return Kind::WhatFor;
    if (HasAny(n, {" where ", " wheres ", " whre ", " how do i get ", " how to get ", " how do you get ",
                   " how can i get ", " who drops ", " what drops ", " drops this ", " drops these ", " drop from ",
                   " dropped by ", " who sells ", " sold by ", " find these ", " find this ", " find it ",
                   " find them ", " find one ", " get these ", " get this ", " get them ", " get one ", " get it ",
                   " come from ", " comes from "}))
        return Kind::Where;
    return Kind::None;
}

// The question as it fits the link: a quest has no drop place (where -> who gives it) and an item no quest chain.
// bare: the line is the link alone, which asks nothing in public and "what is this?" in a whisper.
inline Kind For(Kind asked, bool quest, bool bareWhisper)
{
    if (asked == Kind::None)
        return bareWhisper ? (quest ? Kind::Giver : Kind::WhatFor) : Kind::None;
    if (quest)
        return asked == Kind::Where || asked == Kind::WhatFor || asked == Kind::Farm ? Kind::Giver : asked;
    if (asked == Kind::Prereqs)
        return Kind::None;
    return asked == Kind::Giver ? Kind::Where : asked;
}

inline size_t Words(std::string const& normalized)
{
    size_t const spaces = size_t(std::count(normalized.begin(), normalized.end(), ' '));
    return spaces ? spaces - 1 : 0;
}

// A line without a link that goes on about the topic: short, and not about the people in the chat
// ("where are you", "what level are you" stay ordinary chat).
inline bool FollowsUp(std::string const& n)
{
    return Ask(n) != Kind::None && Words(n) <= 9 &&
           !HasAny(n, {" are you ", " r u ", " are u ", " you at ", " u at ", " are we ", " you going ",
                       " you guys ", " is everyone ", " your ", " ur "});
}

// ---------------------------------------------------------------- memory

constexpr uint64_t TOPIC_MS = 10 * 60 * 1000;  // as the chat facts of coa-home-server#37
constexpr size_t MEMORY_MAX = 4096;

// What a player last asked about: the link, the bot that answered, and how many sources it has named.
struct Topic
{
    Link link;
    uint64_t bot = 0;
    uint64_t atMs = 0;
    uint32_t told = 0;  // sources named so far: "anything closer?" names the next one
};

// A link kept by who it belongs to (a player's topic, a bot's last linked item), for TOPIC_MS.
template <class T>
class Recent
{
public:
    void Set(uint64_t key, T value, uint64_t nowMs)
    {
        if (kept_.size() >= MEMORY_MAX && !kept_.count(key))
        {
            for (auto it = kept_.begin(); it != kept_.end();)
                it = nowMs > it->second.second + TOPIC_MS ? kept_.erase(it) : std::next(it);
            if (kept_.size() >= MEMORY_MAX)
                kept_.clear();
        }
        kept_[key] = {std::move(value), nowMs};
    }

    T const* Get(uint64_t key, uint64_t nowMs) const
    {
        auto it = kept_.find(key);
        return it == kept_.end() || nowMs > it->second.second + TOPIC_MS ? nullptr : &it->second.first;
    }

    // When it was kept, 0 for nothing still fresh.
    uint64_t At(uint64_t key, uint64_t nowMs) const
    {
        auto it = kept_.find(key);
        return it == kept_.end() || nowMs > it->second.second + TOPIC_MS ? 0 : it->second.second;
    }

    size_t Size() const { return kept_.size(); }

private:
    std::unordered_map<uint64_t, std::pair<T, uint64_t>> kept_;
};

// What a line asks, and about which link: the line's own first link, else (a follow-up) the player's topic, else
// the item or quest a bot of the talk last linked (botLinked: the whispered bot's, or a bot of the party's). None:
// the line is not for this feature.
struct Heard
{
    Kind kind = Kind::None;
    Link link;
    bool followUp = false;  // no link in the line: the topic was the player's own
};

inline Heard Hear(std::string const& msg, std::string const& normalized, bool whisper, Topic const* topic,
                  Link const* botLinked)
{
    Heard out;
    std::vector<Link> const links = LinksOf(msg);
    if (!links.empty())
    {
        out.link = links.front();
        out.kind = For(Ask(normalized), out.link.quest, whisper && normalized == " ");
        return out;
    }
    if (!FollowsUp(normalized))
        return out;
    if (topic)
    {
        out.link = topic->link;
        out.followUp = true;
    }
    else if (botLinked)
        out.link = *botLinked;
    else
        return out;
    out.kind = For(Ask(normalized), out.link.quest, false);
    return out;
}

// One question of a player every few seconds: a pasted wall of links is one question.
constexpr uint64_t PLAYER_GAP_MS = 4000;

// ---------------------------------------------------------------- facts

enum class From : uint8_t
{
    Drop,        // a creature's loot
    Object,      // a chest, a node
    Fishing,
    Skinning,
    Pickpocket,
    Vendor,
    Craft,       // name: the profession, or the recipe
    Quest,       // a quest reward
};

struct Source
{
    From from = From::Drop;
    std::string name;
    std::string zone;
    float chance = 0.0f;  // percent; 0: not known
    uint32_t spawns = 0;
    uint32_t minLevel = 0, maxLevel = 0;
    bool elite = false;
};

struct ItemFacts
{
    std::string name;   // the item's link; empty: the item does not exist
    std::string kind;   // "a trade good", "a two-handed sword"
    std::string use;    // its use or equip effect, its description
    uint32_t requiredLevel = 0;
    std::vector<Source> sources;         // best first (Rank)
    std::vector<std::string> neededFor;  // quests that ask for it
    std::vector<std::string> makes;      // what it is a reagent for
    std::string set;
    std::string starts;  // the quest it starts
};

struct QuestFacts
{
    std::string name;  // the quest's link; empty: the quest does not exist
    uint32_t minLevel = 0;
    int32_t level = 0;
    std::vector<std::string> before;  // the quests to do first, the earliest first
    bool anyOfBefore = false;         // one of them is enough
    std::vector<std::string> needs;   // "level 20", "Mage only", "Engineering 150", "Honored with Ravenholdt"
    std::string giver;
    std::string giverZone;
    std::string next;
};

// The chance of an item in a loot table, in percent. own: its own chance; a grouped row with chance 0 shares what the
// explicit chances of its group leave (equal: the rows of the group with chance 0, explicitSum: the others' sum).
// parent: the chance of the reference it sits in, 100 for a direct row.
inline float Chance(float own, uint32_t group, uint32_t equal, float explicitSum, float parent)
{
    float pct = own < 0 ? -own : own;
    if (pct <= 0.0f && group && equal)
        pct = std::max(0.0f, 100.0f - explicitSum) / float(equal);
    return std::min(100.0f, pct) * std::min(100.0f, parent < 0 ? -parent : parent) / 100.0f;
}

inline bool Killed(From from) { return from == From::Drop || from == From::Skinning || from == From::Pickpocket; }
inline bool Farmed(From from) { return Killed(from) || from == From::Object || from == From::Fishing; }

// How good a place is to farm: the drop chance by how many of them there are (40 and more count the same).
inline float FarmScore(Source const& s)
{
    return Farmed(s.from) ? std::max(s.chance, 0.01f) * float(std::min<uint32_t>(std::max<uint32_t>(s.spawns, 1), 40))
                          : 0.0f;
}

// Best first: a vendor (always there), then the places to farm by their score, then a recipe, then a quest reward.
inline void Rank(std::vector<Source>& sources)
{
    auto weight = [](Source const& s)
    {
        if (s.from == From::Vendor)
            return 1e9f;
        if (s.from == From::Craft)
            return 0.002f;
        if (s.from == From::Quest)
            return 0.001f;
        return 1.0f + FarmScore(s);
    };
    std::stable_sort(sources.begin(), sources.end(),
                     [&](Source const& a, Source const& b) { return weight(a) > weight(b); });
}

// The best place to farm, -1 for none.
inline int BestFarm(std::vector<Source> const& sources)
{
    int best = -1;
    for (size_t i = 0; i < sources.size(); ++i)
        if (Farmed(sources[i].from) && (best < 0 || FarmScore(sources[i]) > FarmScore(sources[size_t(best)])))
            best = int(i);
    return best;
}

// ---------------------------------------------------------------- the answer

// "12%", "2.5%", "under 1%"; empty when the chance is not known.
inline std::string Pct(float chance)
{
    if (chance <= 0.0f)
        return "";
    if (chance < 1.0f)
        return "under 1%";
    char buf[16];
    if (chance >= 10.0f || chance == float(int(chance)))
        std::snprintf(buf, sizeof(buf), "%d%%", int(chance + 0.5f));
    else
        std::snprintf(buf, sizeof(buf), "%.1f%%", chance);
    return buf;
}

inline std::string Levels(Source const& s)
{
    if (!s.maxLevel)
        return "";
    std::string text = "level " + std::to_string(s.minLevel ? s.minLevel : s.maxLevel);
    if (s.minLevel && s.minLevel != s.maxLevel)
        text += "-" + std::to_string(s.maxLevel);
    return text + (s.elite ? " elite" : "");
}

inline std::string In(std::string const& zone) { return zone.empty() ? "" : " in " + zone; }

// A source as a few words: "Defias Pillager in Westfall (12%)", "fishing in Stranglethorn Vale".
inline std::string Place(Source const& s)
{
    std::string const pct = Pct(s.chance);
    std::string const odds = pct.empty() ? "" : " (" + pct + ")";
    switch (s.from)
    {
        case From::Drop:
            return s.name + In(s.zone) + odds;
        case From::Object:
            return s.name + In(s.zone) + odds;
        case From::Fishing:
            return "fishing" + In(s.zone) + odds;
        case From::Skinning:
            return "skinning " + s.name + In(s.zone) + odds;
        case From::Pickpocket:
            return "pickpocketing " + s.name + In(s.zone) + odds;
        case From::Vendor:
            return s.name + " sells it" + In(s.zone);
        case From::Craft:
            return "crafted with " + s.name;
        case From::Quest:
            return "a reward of the quest " + s.name;
    }
    return "";
}

inline std::string List(std::vector<std::string> const& names, size_t most, char const* last)
{
    std::string text;
    size_t const n = std::min(names.size(), most);
    for (size_t i = 0; i < n; ++i)
        text += (i ? (i + 1 == n ? std::string(" ") + last + " " : std::string(", ")) : std::string()) + names[i];
    return text;
}

struct Answer
{
    std::string text;
    uint32_t told = 0;  // the topic's count of sources named, after this answer
};

inline char const* NoIdea(uint32_t pick) { return pick % 2 ? "no clue, sorry" : "no idea, sorry"; }

// The answer about an item, only from its facts. told: the sources already named to this player; pick: any number,
// it varies the wording.
inline Answer AnswerItem(Kind kind, ItemFacts const& f, uint32_t told, uint32_t pick)
{
    Answer out;
    out.told = told;
    if (f.name.empty())
    {
        out.text = NoIdea(pick);
        return out;
    }
    std::vector<Source> const& s = f.sources;
    switch (kind)
    {
        case Kind::Where:
        {
            if (s.empty())
            {
                out.text = pick % 2 ? "no idea where that comes from, sorry" : "no idea, sorry";
                return out;
            }
            Source const& first = s.front();
            if (first.from == From::Drop)
                out.text = (pick % 2 ? "drops from " : "you get it from ") + Place(first);
            else if (first.from == From::Object)
                out.text = "its in " + Place(first);
            else
                out.text = Place(first);
            out.told = 1;
            if (s.size() > 1 && s[1].from != first.from)
            {
                out.text += ". also " + Place(s[1]);
                out.told = 2;
            }
            return out;
        }
        case Kind::Farm:
        {
            int const best = BestFarm(s);
            if (best < 0)
            {
                if (!s.empty())
                {
                    out.text = "you dont farm it, " + Place(s.front());
                    out.told = 1;
                }
                else
                    out.text = NoIdea(pick);
                return out;
            }
            Source const& b = s[size_t(best)];
            std::string const where = b.zone.empty() ? "" : b.zone + ", ";
            if (Killed(b.from))
            {
                std::string detail = Pct(b.chance);
                if (std::string const lv = Levels(b); !lv.empty())
                    detail += (detail.empty() ? "" : ", ") + lv;
                char const* verb =
                    b.from == From::Skinning ? "skin " : b.from == From::Pickpocket ? "pickpocket " : "kill ";
                out.text = where + verb + b.name + (detail.empty() ? "" : " (" + detail + ")");
            }
            else if (b.from == From::Fishing)
                out.text = "fish" + In(b.zone) + (Pct(b.chance).empty() ? "" : " (" + Pct(b.chance) + ")");
            else
                out.text = where + "look for " + b.name + (Pct(b.chance).empty() ? "" : " (" + Pct(b.chance) + ")");
            out.told = uint32_t(best) + 1;
            return out;
        }
        case Kind::Closer:
        {
            if (told < s.size())
            {
                out.text = (pick % 2 ? "theres also " : "also ") + Place(s[told]);
                out.told = told + 1;
            }
            else
                out.text = s.empty() ? NoIdea(pick) : "thats the only place i know";
            return out;
        }
        case Kind::Level:
        {
            Source const* last = told && told <= s.size() ? &s[told - 1] : nullptr;
            if (last && !Levels(*last).empty())
                out.text = last->name + ": " + Levels(*last);
            else if (f.requiredLevel)
                out.text = "you need level " + std::to_string(f.requiredLevel) + " to use it";
            else
                out.text = "not sure about the level, sorry";
            return out;
        }
        case Kind::WhatFor:
        {
            std::vector<std::string> parts;
            if (!f.neededFor.empty())
                parts.push_back("you need it for the quest " + List(f.neededFor, 2, "and"));
            if (!f.starts.empty())
                parts.push_back("it starts the quest " + f.starts);
            if (!f.makes.empty())
                parts.push_back("its used to make " + List(f.makes, 3, "and"));
            if (!f.set.empty())
                parts.push_back("part of " + f.set);
            if (!f.use.empty() && parts.size() < 2)
                parts.push_back(f.use);
            if (parts.empty())
                out.text = f.kind.empty() ? NoIdea(pick) : "just " + f.kind + ", nothing special that i know of";
            else
            {
                out.text = f.kind.empty() ? "" : f.kind + ". ";
                for (size_t i = 0; i < parts.size() && i < 2; ++i)
                    out.text += (i ? ". " : "") + parts[i];
            }
            return out;
        }
        default:
            out.text = NoIdea(pick);
            return out;
    }
}

// The answer about a quest, only from its facts.
inline Answer AnswerQuest(Kind kind, QuestFacts const& f, uint32_t pick)
{
    Answer out;
    if (f.name.empty())
    {
        out.text = NoIdea(pick);
        return out;
    }
    switch (kind)
    {
        case Kind::Prereqs:
        {
            std::string const needs = List(f.needs, 4, "and");
            if (f.before.empty())
                out.text = needs.empty() ? "none, you can just pick it up" : "no quests before it, you need " + needs;
            else
            {
                out.text = f.anyOfBefore ? "you need one of " + List(f.before, 4, "or") + " first"
                                         : "you need " + List(f.before, 4, "then") + " first";
                if (!needs.empty())
                    out.text += ", and " + needs;
            }
            return out;
        }
        case Kind::Level:
            out.text = f.minLevel ? "you need level " + std::to_string(f.minLevel) : "no level needed";
            if (f.level > 0 && uint32_t(f.level) != f.minLevel)
                out.text += ", its a level " + std::to_string(f.level) + " quest";
            return out;
        case Kind::Giver:
        case Kind::Closer:
            if (f.giver.empty())
                out.text = pick % 2 ? "no idea who gives it, sorry" : "not sure who gives it, sorry";
            else
                out.text = f.giver + In(f.giverZone) + " gives it";
            return out;
        default:
            out.text = NoIdea(pick);
            return out;
    }
}

// The same facts as plain sentences, for a language model that words the answer itself (Playerbot Characters).
inline std::string FactsText(ItemFacts const& f)
{
    if (f.name.empty())
        return "Facts from the server database: this item is not in the database. Say plainly that you don't know.";
    std::string text = "Facts from the server database about " + f.name + ".";
    if (!f.kind.empty())
        text += " It is " + f.kind + ".";
    if (f.requiredLevel)
        text += " Required level: " + std::to_string(f.requiredLevel) + ".";
    if (!f.use.empty())
        text += " " + f.use + ".";
    if (f.sources.empty())
        text += " Sources: none known.";
    else
    {
        text += " Sources, best first:";
        for (size_t i = 0; i < f.sources.size() && i < 4; ++i)
        {
            Source const& s = f.sources[i];
            text += " " + std::to_string(i + 1) + ") " + Place(s);
            if (Killed(s.from) && !Levels(s).empty())
                text += ", " + Levels(s);
            if (Farmed(s.from) && s.spawns > 1)
                text += ", " + std::to_string(s.spawns) + " of them spawn";
            text += ".";
        }
    }
    if (!f.neededFor.empty())
        text += " Needed for the quest " + List(f.neededFor, 3, "and") + ".";
    if (!f.makes.empty())
        text += " Used to make " + List(f.makes, 4, "and") + ".";
    if (!f.set.empty())
        text += " Part of " + f.set + ".";
    if (!f.starts.empty())
        text += " It starts the quest " + f.starts + ".";
    return text;
}

inline std::string FactsText(QuestFacts const& f)
{
    if (f.name.empty())
        return "Facts from the server database: this quest is not in the database. Say plainly that you don't know.";
    std::string text = "Facts from the server database about the quest " + f.name + ".";
    if (f.before.empty())
        text += " Quests to do first: none.";
    else
        text += std::string(" Quests to do first") + (f.anyOfBefore ? " (one of them is enough): " : ", in order: ") +
                List(f.before, 6, f.anyOfBefore ? "or" : "then") + ".";
    text += " Other requirements: " + (f.needs.empty() ? std::string("none") : List(f.needs, 6, "and")) + ".";
    if (f.level > 0)
        text += " Quest level: " + std::to_string(f.level) + ".";
    if (!f.giver.empty())
        text += " Given by " + f.giver + In(f.giverZone) + ".";
    else
        text += " Quest giver: not known.";
    if (!f.next.empty())
        text += " It leads to " + f.next + ".";
    return text;
}
}  // namespace CoaItemAsk

#endif
