#include "CoaChatFactsRules.h"

#include <cassert>
#include <map>
#include <string>

int main()
{
    using namespace CoaChatFacts;
    using CoaLive::Line;

    // The reported line: a group claim for a quest, the generic quest replaced by the bot's real one.
    Tagged elite = Tag("need one more for the elite quest, pst");
    assert(elite.fact == GROUP_QUEST);
    assert(elite.text == "need one more for %groupquest, pst");
    Tagged help = Tag("lf someone to help with a group quest in %zone");
    assert(help.fact == GROUP_QUEST && help.text == "lf someone to help with %groupquest in %zone");
    assert(Tag("Need 1 more for The Elite Quest").text == "Need 1 more for %groupquest");

    // A call for a group with no quest behind it (the night bank's "LFM Deadmines"): never backed by a chatter bot.
    assert(Tag("LFM Deadmines, need dps").fact == SEEKS_GROUP);
    assert(Tag("lfm wc. on cherche 1 tank. up ?").fact == SEEKS_GROUP);
    assert(Tag("LFM Wailing Caverns, on manque tank").fact == SEEKS_GROUP);
    assert(Tag("lfg rfc. need a healer").fact == SEEKS_GROUP);
    assert(Tag("uldaman, lfm 2 dps, need to finish quests").fact == SEEKS_GROUP);
    assert(Tag("anyone want to group for quests?").fact == GROUP_QUEST);
    assert(Tag("Anyone remember the good old days when we didn't need LFG tool to do a dungeon ?").fact.empty());
    assert(Tag("c'etait mieux avant la mise a jour de lfg").fact.empty());

    // Quest and fishing claims.
    assert(Tag("where do i turn this quest in").fact == QUEST_DONE);
    assert(Tag("trying to finish a quest").fact == QUEST);
    assert(Tag("looking for a quest mob").fact == QUEST);
    assert(Tag("questing, u?").fact == QUEST);
    assert(Tag("doing some quests in %zone").fact == QUEST);
    assert(Tag("anyone else just fishing to relax").fact == FISHING);
    assert(Tag("found a really nice fishing spot").fact == FISHING);

    // No claim: greetings, jokes, the zone, someone else's quest.
    for (char const* plain :
         {"%zone is so pretty at night", "brb food", "10 bear pelts. why is it always 10 bear pelts",
          "i swear that quest giver moved", "whoa, someones actually doing the %zone elite quest! kudos",
          "anyone up for a duel near the road", "pro tip: dont pull the whole camp"})
    {
        Tagged t = Tag(plain);
        assert(t.fact.empty() && t.text == plain);
    }

    // Already filled from the game: left alone.
    assert(Tag("LFM %dungeon, %need").fact.empty());
    assert(Tag("need one more for %groupquest").fact.empty());
    assert(Tag("WTS %item, %price").fact.empty());

    assert(Chatter("general_chat") && Chatter("night_zone") && Chatter("wh_doing"));
    assert(!Chatter("lfg_lfm") && !Chatter("wh_help") && !Chatter("boss_pull"));

    // The draw leaves out a claim the bot's facts do not hold, and fills it from them when they do.
    CoaLive::Bank bank;
    Line claim;
    claim.id = 1;
    claim.situation = "general_chat";
    claim.channel = CoaLive::CH_GENERAL;
    claim.text = elite.text;
    claim.fact = elite.fact;
    bank.Add(claim);
    CoaLive::Rng const first{[](uint32_t lo, uint32_t) { return lo; }};
    std::map<std::string, std::string> none{{"zone", "Westfall"}};
    assert(!CoaLive::Draw(bank, "general_chat", 0, 1, CoaLive::ARCH_NONE, false, nullptr, nullptr, none, first).line);
    std::map<std::string, std::string> facts{{"zone", "Westfall"}, {GROUP_QUEST, "[The Defias Brotherhood]"},
                                             {"groupquestzone", "Westfall"}};
    CoaLive::Pick pick = CoaLive::Draw(bank, "general_chat", 0, 1, CoaLive::ARCH_NONE, false, nullptr, nullptr, facts,
                                       first);
    assert(pick.line && pick.text == "need one more for [The Defias Brotherhood], pst");
    Line seeks = claim;
    seeks.id = 2;
    seeks.text = "LFM Deadmines";
    seeks.fact = SEEKS_GROUP;
    CoaLive::Bank lfm;
    lfm.Add(seeks);
    assert(!CoaLive::Draw(lfm, "general_chat", 0, 1, CoaLive::ARCH_NONE, false, nullptr, nullptr, facts, first).line);
    assert(Holds("", none) && !Holds(QUEST, none) && Holds(GROUP_QUEST, facts));

    // The memory: the claim and its quest for 10 minutes, the newest first, five lines a bot.
    Memory memory;
    uint64_t const bot = 42;
    memory.Remember(bot,
                    {1000, "general_chat", "need one more for [Defias], pst", GROUP_QUEST, "[Defias]", "Westfall"});
    memory.Remember(bot, {2000, "general_chat", "brb food", "", "", ""});
    Said const* last = memory.LastClaim(bot, 3000);
    assert(last && last->quest == "[Defias]" && last->zone == "Westfall" && last->fact == GROUP_QUEST);
    assert(memory.LastClaim(bot, 1000 + MEMORY_MS) == last);
    assert(!memory.LastClaim(bot, 1001 + MEMORY_MS));
    assert(!memory.LastClaim(7, 3000));
    for (uint64_t i = 0; i < MEMORY_LINES; ++i)
        memory.Remember(bot, {3000 + i, "general_chat", "lol", "", "", ""});
    assert(!memory.LastClaim(bot, 4000));
    memory.Prune(4000 + MEMORY_MS + 1);
    assert(memory.Bots() == 0);

    // The whispers of the report, after the claim.
    Said said{1000, "general_chat", "need one more for [Defias], pst", GROUP_QUEST, "[Defias]", "Westfall"};
    auto ask = [](char const* whisper, Said const* c)
    { return FollowUp(CoaLive::NormalizeWhisper(CoaLive::AsciiLower(whisper)), c); };
    assert(ask("what one", &said) == Ask::Which);
    assert(ask("what elite quest", &said) == Ask::Which);
    assert(ask("which quest?", &said) == Ask::Which);
    assert(ask("where is it", &said) == Ask::Where);
    assert(ask("me", &said) == Ask::Join);
    assert(ask("inv pls", &said) == Ask::Join);
    assert(ask("hi there", &said) == Ask::None);
    assert(Answer(Ask::Which, &said, true) == Reply::QuestName);
    assert(Answer(Ask::Where, &said, true) == Reply::QuestWhere);
    assert(Answer(Ask::Join, &said, true) == Reply::Inviting);
    assert(Answer(Ask::Join, &said, false) == Reply::CannotInvite);

    // Without a claim: only a clear quest question counts, and it gets a plain answer.
    assert(ask("what one", nullptr) == Ask::Which);
    assert(ask("where is goldshire", nullptr) == Ask::None);
    assert(ask("me", nullptr) == Ask::None);
    assert(Answer(Ask::Which, nullptr, true) == Reply::NotSure);

    // A "me" after a quest claim that was no call for a group is not a join.
    Said turnIn{1000, "general_chat", "where do i turn this quest in", QUEST_DONE, "[Defias]", ""};
    assert(ask("me", &turnIn) == Ask::None);
    assert(Answer(Ask::Where, &turnIn, true) == Reply::QuestName);

    // The answers name the quest of the memory, and nothing else.
    std::string out;
    assert(FillReply(Reply::QuestName, false, &said, first, out) && out == "[Defias], in Westfall");
    assert(FillReply(Reply::QuestName, false, &turnIn, first, out) && out == "[Defias]");
    assert(FillReply(Reply::NotSure, false, nullptr, first, out) && out == "not sure what you mean");
    assert(FillReply(Reply::NotSure, true, nullptr, first, out) && out == "je vois pas de quoi tu parles");
    assert(!FillReply(Reply::QuestWhere, false, nullptr, first, out));
    assert(QuestFactOf(GROUP_QUEST, "") == GROUP_QUEST && QuestFactOf("", "on %quest now") == QUEST);
    assert(QuestFactOf(FISHING, "fishing to relax").empty());
    return 0;
}
