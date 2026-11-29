/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_COACHATFACTSRULES_H
#define PLAYERBOTS_COACHATFACTSRULES_H

#include "CoaLiveRules.h"

#include <cstdint>
#include <deque>
#include <initializer_list>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

// CoA Live chat facts (coa-home-server#37): a bot only says it is doing something when it is. A bank line that
// claims an activity (a group for a quest, a quest, fishing) needs the fact behind it, read from the bot's game
// state; a line whose fact the bot does not have is not drawn. What a bot said in public is kept 10 minutes with the
// facts that filled it, so that a whisper right after ("which quest?") is answered from them, or plainly not.
// Pure rules; CoaLive.cpp reads the facts and plays the answers.
namespace CoaChatFacts
{
// The fact keys. Each is also a placeholder: "%groupquest" is the quest link, "%groupquestzone" its zone.
constexpr char const* GROUP_QUEST = "groupquest";  // an open elite or group quest of the bot's zone, bot ungrouped
constexpr char const* QUEST = "quest";              // a quest of the bot's log, not done yet
constexpr char const* QUEST_DONE = "questdone";     // a quest of the bot's log, ready to turn in
constexpr char const* FISHING = "fishing";          // the bot is at the water
constexpr char const* SEEKS_GROUP = "seeksgroup";   // a group being formed: no chatter bot ever forms one

inline bool HasAny(std::string const& padded, std::initializer_list<char const*> words)
{
    for (char const* w : words)
        if (padded.find(w) != std::string::npos)
            return true;
    return false;
}

// "lfg" said for oneself ("lfg rfc", "im lfg"), not the tool ("before the lfg tool", "sans lfg").
inline bool SaysLfg(std::string const& n)
{
    return n.rfind(" lfg ", 0) == 0 || HasAny(n, {" im lfg ", " i m lfg ", " lfg for ", " lfg need ", " lfg heal ",
                                                  " lfg tank ", " lfg dps "});
}

inline bool SeeksGroup(std::string const& n)
{
    if (SaysLfg(n))
        return true;
    if (HasAny(n, {" need one more ", " need 1 more ", " need two more ", " need 2 more ", " need a few more ",
                   " one more for ", " lfm ", " lf1m ", " lf2m ", " lf3m ", " lf4m ", " lf group ",
                   " lf party ", " lf someone ", " lf ppl ", " lf people ", " lf more ", " looking for group ",
                   " looking for a group ", " looking for more ", " looking for people ", " looking for someone ",
                   " anyone want to group ", " anyone wanna group ", " want to group ", " wanna group ",
                   " il manque ", " il nous manque ", " qui veut grouper ", " cherche groupe ",
                   " cherche un groupe "}))
        return true;
    for (char const* role : {"tank", "heal", "healer", "heals", "healz", "dps"})
        for (char const* lead : {" need a ", " need ", " lf ", " looking for a ", " besoin de ", " besoin d un ",
                                 " on cherche ", " on cherche un ", " cherche un ", " manque un ", " manque "})
            if (n.find(std::string(lead) + role + " ") != std::string::npos)
                return true;
    return false;
}

// A dungeon or a raid by name: a group for it is never what a chatter bot is doing.
inline bool NamesDungeon(std::string const& n)
{
    return HasAny(n, {" rfc ", " ragefire ", " wc ", " wailing caverns ", " deadmines ", " vc ", " sfk ",
                      " shadowfang ", " bfd ", " blackfathom ", " stockade ", " stocks ", " gnomer ", " gnomeregan ",
                      " rfk ", " razorfen ", " sm ", " scarlet ", " rfd ", " ulda ", " uldaman ", " zf ",
                      " zul farrak ", " mara ", " maraudon ", " st ", " sunken temple ", " brd ", " blackrock ",
                      " lbrs ", " ubrs ", " dm ", " dire maul ", " diremaul ", " strat ", " strath ", " stratholme ",
                      " stratolme ", " scholo ", " scholomance ", " zg ", " zul gurub ", " mc ", " molten core ",
                      " ony ", " onyxia ", " bwl ", " aq ", " ahn qiraj ", " naxx ", " naxxramas ", " dungeon ",
                      " donjon ", " raid "});
}

inline bool NamesQuest(std::string const& n)
{
    return HasAny(n, {" quest ", " quests ", " quete ", " quetes ", " quête ", " quêtes ", " elite "});
}

inline bool TurnsQuestIn(std::string const& n)
{
    return HasAny(n, {" turn this quest in ", " turn in this quest ", " turn it in ", " turn this in ",
                      " where do i turn ", " rendre cette quete ", " rendre cette quête ", " ou rendre "});
}

inline bool OnAQuest(std::string const& n)
{
    return HasAny(n, {" my quest ", " my quests ", " this quest ", " finish a quest ", " finish this quest ",
                      " finish my quest ", " quest mob ", " questing ", " doing quests ", " doing some quests ",
                      " doing a quest ", " on a quest ", " ma quete ", " ma quête ", " mes quetes ",
                      " mes quêtes ", " cette quete ", " cette quête "});
}

inline bool Fishes(std::string const& n)
{
    return HasAny(n, {" fishing to relax ", " im fishing ", " i m fishing ", " just fishing ", " been fishing ",
                      " nice fishing spot ", " je peche ", " je pêche ", " en train de pecher ",
                      " en train de pêcher "});
}

// The placeholders that already tie a line to the game (the LFG lines' %dungeon and %need, the Trade lines' %item):
// such a line is grounded as it is.
inline bool Grounded(std::string const& text)
{
    for (std::string const& p : CoaLive::Placeholders(text))
        if (p == GROUP_QUEST || p == QUEST || p == QUEST_DONE || p == "dungeon" || p == "need" || p == "item" ||
            p == "price")
            return true;
    return false;
}

// The situations of free chatter, where a line may claim what the bot is doing. Answers to a player, the LFG and
// Trade offers (already filled from the game) and the events (a boss pull, a level up) are left as they are.
inline bool Chatter(std::string const& situation)
{
    for (char const* s : {"general_chat", "night_zone", "night_world", "night_chat", "guild_idle", "inn_idle",
                          "city_idle", "trade_chat", "wh_doing"})
        if (situation == s)
            return true;
    return false;
}

struct Tagged
{
    std::string text;
    std::string fact;  // empty: the line claims nothing
};

// A bank line as CoA Live draws it: the fact its claim needs, and the quest it names generically replaced by the
// bot's real one ("need one more for the elite quest" -> "need one more for %groupquest").
inline Tagged Tag(std::string const& text)
{
    Tagged out{text, ""};
    if (Grounded(text))
        return out;
    std::string const n = CoaLive::NormalizeWhisper(CoaLive::AsciiLower(text));
    if (SeeksGroup(n))
    {
        if (!NamesQuest(n) || NamesDungeon(n))
        {
            out.fact = SEEKS_GROUP;
            return out;
        }
        out.fact = GROUP_QUEST;
        std::string const lower = CoaLive::AsciiLower(text);
        for (char const* generic : {"the elite quest", "an elite quest", "this elite quest", "that elite quest",
                                    "a group quest", "the group quest", "this group quest", "la quete elite",
                                    "la quête élite", "une quete de groupe",
                                    "une quête de groupe", "la quete de groupe",
                                    "la quête de groupe"})
            if (size_t at = lower.find(generic); at != std::string::npos)
            {
                out.text = text.substr(0, at) + "%" + GROUP_QUEST + text.substr(at + std::string(generic).size());
                break;
            }
        return out;
    }
    if (TurnsQuestIn(n))
        out.fact = QUEST_DONE;
    else if (OnAQuest(n))
        out.fact = QUEST;
    else if (Fishes(n))
        out.fact = FISHING;
    return out;
}

// The facts of this moment hold the line's claim.
inline bool Holds(std::string const& fact, std::map<std::string, std::string> const& facts)
{
    if (fact.empty())
        return true;
    auto it = facts.find(fact);
    return it != facts.end() && !it->second.empty();
}

// The quest a line named, for the memory: its fact, else the first quest placeholder of its text.
inline std::string QuestFactOf(std::string const& fact, std::string const& text)
{
    if (fact == GROUP_QUEST || fact == QUEST || fact == QUEST_DONE)
        return fact;
    for (std::string const& p : CoaLive::Placeholders(text))
        if (p == GROUP_QUEST || p == QUEST || p == QUEST_DONE)
            return p;
    return "";
}

// ---------------------------------------------------------------- memory

constexpr uint64_t MEMORY_MS = 10 * 60 * 1000;
constexpr size_t MEMORY_LINES = 5;
constexpr size_t MEMORY_BOTS_MAX = 4096;

struct Said
{
    uint64_t atMs = 0;
    std::string situation;
    std::string text;
    std::string fact;   // the claim of the line, empty for none
    std::string quest;  // the quest it named (a link), empty for none
    std::string zone;   // that quest's zone
};

class Memory
{
public:
    void Remember(uint64_t bot, Said said)
    {
        if (said_.size() >= MEMORY_BOTS_MAX && !said_.count(bot))
            Prune(said.atMs);
        std::deque<Said>& lines = said_[bot];
        lines.push_back(std::move(said));
        while (lines.size() > MEMORY_LINES)
            lines.pop_front();
    }

    // The newest line of the last 10 minutes that named a quest, or claimed a group.
    Said const* LastClaim(uint64_t bot, uint64_t nowMs) const
    {
        auto it = said_.find(bot);
        if (it == said_.end())
            return nullptr;
        for (auto s = it->second.rbegin(); s != it->second.rend(); ++s)
        {
            if (nowMs > s->atMs + MEMORY_MS)
                break;
            if (!s->quest.empty() || s->fact == GROUP_QUEST)
                return &*s;
        }
        return nullptr;
    }

    void Prune(uint64_t nowMs)
    {
        for (auto it = said_.begin(); it != said_.end();)
            it = it->second.empty() || nowMs > it->second.back().atMs + MEMORY_MS ? said_.erase(it) : std::next(it);
        if (said_.size() >= MEMORY_BOTS_MAX)
            said_.clear();
    }

    size_t Bots() const { return said_.size(); }

private:
    std::unordered_map<uint64_t, std::deque<Said>> said_;
};

// ---------------------------------------------------------------- whispers after a claim

enum class Ask : uint8_t
{
    None,
    Which,  // "what one", "which quest"
    Where,  // "where is it"
    Join,   // "me", "inv", "i can help"
};

// What a whisper asks about the bot's last claim (Memory::LastClaim, null for none). A vaguer question ("which?",
// "where?") only counts after a claim, and a "me" or "inv" only after a call for a group. normalized:
// NormalizeWhisper.
inline Ask FollowUp(std::string const& normalized, Said const* claim)
{
    if (HasAny(normalized, {" what one ", " which one ", " wich one ", " what quest ", " which quest ",
                            " wich quest ", " wat quest ", " what elite ", " which elite ", " quelle quete ",
                            " quelle quête "}))
        return Ask::Which;
    if (!claim)
        return Ask::None;
    if (HasAny(normalized, {" which ", " what for ", " for what ", " what is it ", " whats it ", " what s it ",
                            " laquelle ", " lequel ", " c est quoi ", " quoi comme ", " pour quoi "}))
        return Ask::Which;
    if (HasAny(normalized, {" where ", " wheres ", " ou ca ", " où ", " ou est ", " c est ou "}))
        return Ask::Where;
    if (claim->fact == GROUP_QUEST &&
        HasAny(normalized, {" me ", " inv ", " invite ", " i can help ", " ill help ", " i ll help ", " i can come ",
                            " can i join ", " ill join ", " i ll join ", " count me in ", " im in ", " i m in ",
                            " sure ", " yes ", " yep ", " ok ", " group ", " grp ", " moi ", " je viens ",
                            " j arrive "}))
        return Ask::Join;
    return Ask::None;
}

enum class Reply : uint8_t
{
    QuestName,     // "%quest, in %questzone"
    QuestWhere,    // "in %questzone"
    Inviting,      // "sure, inv" (the invite goes with it)
    CannotInvite,  // "cant inv rn, sorry"
    NotSure,       // "not sure what you mean"
};

// The answers, short and plain, in the bots' language (English or French). %quest and %questzone are the quest the
// bot named and its zone; a line whose placeholder has no value is skipped.
inline std::vector<std::string> const& Lines(Reply reply, bool french)
{
    static std::vector<std::string> const en[] = {
        {"%quest, in %questzone", "%quest. its in %questzone", "%quest"},
        {"in %questzone", "%questzone", "%questzone, for %quest"},
        {"sure, inv", "yep, sending inv", "cool, inviting"},
        {"cant inv rn, sorry", "sorry, cant invite right now"},
        {"not sure what you mean", "sorry, not sure what you mean"},
    };
    static std::vector<std::string> const fr[] = {
        {"%quest, en %questzone", "%quest. c'est en %questzone", "%quest"},
        {"en %questzone", "%questzone", "%questzone, pour %quest"},
        {"ok j'invite", "ouais, j'invite"},
        {"peux pas inviter là, désolé"},
        {"je vois pas de quoi tu parles", "pas sûr de comprendre"},
    };
    return (french ? fr : en)[static_cast<uint8_t>(reply)];
}

// The answer to a whisper about the bot's last claim. The memory names the quest; without one, the bot says plainly
// that it does not follow. Join: Inviting when the bot can invite, else CannotInvite.
inline Reply Answer(Ask ask, Said const* claim, bool canInvite)
{
    if (ask == Ask::Join && claim && claim->fact == GROUP_QUEST)
        return canInvite ? Reply::Inviting : Reply::CannotInvite;
    if (!claim || claim->quest.empty())
        return Reply::NotSure;
    return ask == Ask::Where && !claim->zone.empty() ? Reply::QuestWhere : Reply::QuestName;
}

inline std::map<std::string, std::string> ReplyValues(Said const* claim)
{
    std::map<std::string, std::string> values;
    if (claim)
    {
        values["quest"] = claim->quest;
        values["questzone"] = claim->zone;
    }
    return values;
}

// A line of the reply filled with the claim's quest; false when none fills.
inline bool FillReply(Reply reply, bool french, Said const* claim, CoaLive::Rng const& rng, std::string& out)
{
    std::map<std::string, std::string> const values = ReplyValues(claim);
    std::vector<std::string> const& lines = Lines(reply, french);
    std::vector<size_t> order;
    for (size_t i = 0; i < lines.size(); ++i)
        order.push_back(i);
    while (!order.empty())
    {
        size_t const k = rng.between(0, uint32_t(order.size() - 1));
        if (CoaLive::Fill(lines[order[k]], values, out))
            return true;
        order.erase(order.begin() + k);
    }
    return false;
}
}  // namespace CoaChatFacts

#endif
