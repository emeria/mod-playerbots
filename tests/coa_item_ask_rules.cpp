#include "CoaItemAskRules.h"
#include "CoaLiveRules.h"

#include <cassert>
#include <string>

int main()
{
    using namespace CoaItemAsk;

    std::string const cloth = "|cffffffff|Hitem:2589:0:0:0:0:0:0:0:80|h[Linen Cloth]|h|r";
    std::string const broom = "|cffffffff|Hitem:3335:0:0:0:0:0:0:0:80|h[Farmer's Broom]|h|r";
    std::string const quest = "|cffffff00|Hquest:166:22|h[The Defias Brotherhood]|h|r";
    auto norm = [](std::string const& msg)
    {
        return CoaLive::NormalizeWhisper(CoaLive::AsciiLower(WithoutLinks(msg)));
    };
    auto hear = [&](std::string const& msg, bool whisper = false, Topic const* topic = nullptr,
                    Link const* linked = nullptr)
    {
        return Hear(msg, norm(msg), whisper, topic, linked);
    };

    // Links: items and quests, in order; anything else is not one.
    std::vector<Link> links = LinksOf(cloth + " and " + quest);
    assert(links.size() == 2 && !links[0].quest && links[0].id == 2589 && links[1].quest && links[1].id == 166);
    assert(LinksOf("|cff71d5ff|Hspell:133|h[Fireball]|h|r").empty());
    assert(LinksOf("no link here |H").empty());
    assert(WithoutLinks(cloth + " where do i find these") == "  where do i find these");

    // The owner's three examples.
    Heard where = hear(cloth + " where do I find these");
    assert(where.kind == Kind::Where && where.link.id == 2589 && !where.link.quest && !where.followUp);
    Heard prereqs = hear(quest + " any prereqs for this?");
    assert(prereqs.kind == Kind::Prereqs && prereqs.link.quest && prereqs.link.id == 166);
    assert(hear(cloth + " best place to farm this").kind == Kind::Farm);

    // The words of an item's name are not the question.
    assert(hear(broom + " what is it for").kind == Kind::WhatFor);
    assert(hear(broom).kind == Kind::None);

    // A link with no question about it is ordinary chat: nobody answers a trade offer or a "need this?".
    assert(hear("WTS " + cloth + " 2g").kind == Kind::None);
    assert(hear(cloth + " anyone need?").kind == Kind::None);
    assert(hear("lol " + cloth).kind == Kind::None);

    // A quest has no drop place: "where" asks who gives it. An item has no quest chain.
    assert(hear(quest + " where do i get this").kind == Kind::Giver);
    assert(hear(quest + " who gives it").kind == Kind::Giver);
    assert(hear(quest + " what level").kind == Kind::Level);
    assert(hear(cloth + " any prereqs?").kind == Kind::None);
    assert(hear(cloth + " who sells this").kind == Kind::Where);

    // The reported whisper: a bot linked a card, "whats that for" got "?". The link alone, whispered back, asks too.
    Link const card{false, 31882};
    Heard what = hear("whats that for", true, nullptr, &card);
    assert(what.kind == Kind::WhatFor && what.link == card);
    assert(hear(cloth, true).kind == Kind::WhatFor);
    assert(hear(quest, true).kind == Kind::Giver);
    assert(hear("whats that for", true).kind == Kind::None);

    // Follow-ups: no link, the player's topic.
    Topic const topic{{false, 2589}, 7, 1000, 1};
    Heard level = hear("what level are they?", false, &topic);
    assert(level.kind == Kind::Level && level.followUp && level.link.id == 2589);
    assert(hear("anything closer?", false, &topic).kind == Kind::Closer);
    assert(hear("who gives it?", false, &topic).kind == Kind::Where);
    Topic const questTopic{{true, 166}, 7, 1000, 0};
    assert(hear("who gives it?", false, &questTopic).kind == Kind::Giver);
    // Chat about the people of the party, or a long line, is not a follow-up.
    assert(hear("where are you", false, &topic).kind == Kind::None);
    assert(hear("what level are you guys", false, &topic).kind == Kind::None);
    assert(hear("ok thanks", false, &topic).kind == Kind::None);
    assert(hear("i was wondering where we should go next after this dungeon is finally done", false, &topic).kind ==
           Kind::None);
    assert(hear("what level are they?").kind == Kind::None);

    // The memory: 10 minutes, per key.
    Recent<Topic> topics;
    topics.Set(1, topic, 1000);
    assert(topics.Get(1, 1000 + TOPIC_MS) && topics.Get(1, 1000 + TOPIC_MS)->link.id == 2589);
    assert(!topics.Get(1, 1001 + TOPIC_MS) && !topics.Get(2, 1000));
    assert(topics.At(1, 2000) == 1000 && topics.At(1, 1001 + TOPIC_MS) == 0);

    // Chances: an explicit one, an equal share of what a group leaves, and through a reference.
    assert(Chance(12.0f, 0, 0, 0.0f, 100.0f) == 12.0f);
    assert(Chance(0.0f, 1, 4, 20.0f, 100.0f) == 20.0f);
    assert(Chance(0.0f, 1, 4, 20.0f, 5.0f) == 1.0f);
    assert(Chance(0.0f, 0, 0, 0.0f, 100.0f) == 0.0f);
    assert(Chance(-35.0f, 0, 0, 0.0f, 100.0f) == 35.0f);
    assert(Pct(12.4f) == "12%" && Pct(2.5f) == "2.5%" && Pct(0.2f) == "under 1%" && Pct(0.0f).empty());
    assert(Pct(3.0f) == "3%");

    // The facts of an item, ranked: the vendor first, then the best place to farm.
    ItemFacts item;
    item.name = "[Linen Cloth]";
    item.kind = "a trade good";
    Source pillager{From::Drop, "Defias Pillager", "Westfall", 30.0f, 60, 14, 15, false};
    Source kobold{From::Drop, "Kobold Vermin", "Elwynn Forest", 40.0f, 5, 1, 2, false};
    Source chest{From::Object, "Battered Chest", "Westfall", 10.0f, 3, 0, 0, false};
    item.sources = {kobold, chest, pillager};
    Rank(item.sources);
    assert(item.sources[0].name == "Defias Pillager" && item.sources[1].name == "Kobold Vermin");
    assert(BestFarm(item.sources) == 0);

    Answer a = AnswerItem(Kind::Where, item, 0, 0);
    assert(a.text == "you get it from Defias Pillager in Westfall (30%)" && a.told == 1);
    a = AnswerItem(Kind::Farm, item, 0, 0);
    assert(a.text == "Westfall, kill Defias Pillager (30%, level 14-15)" && a.told == 1);
    // "what level are they?" is about the place just named; "anything closer?" names the next one, then no more.
    assert(AnswerItem(Kind::Level, item, 1, 0).text == "Defias Pillager: level 14-15");
    a = AnswerItem(Kind::Closer, item, 1, 0);
    assert(a.text == "also Kobold Vermin in Elwynn Forest (40%)" && a.told == 2);
    a = AnswerItem(Kind::Closer, item, 2, 0);
    assert(a.text == "also Battered Chest in Westfall (10%)" && a.told == 3);
    assert(AnswerItem(Kind::Closer, item, 3, 0).text == "thats the only place i know");

    // A vendor and a drop: both are named. A recipe is not a place to farm.
    ItemFacts sold = item;
    sold.sources.push_back({From::Vendor, "Tharynn Bouden", "Elwynn Forest", 0.0f, 1, 0, 0, false});
    Rank(sold.sources);
    a = AnswerItem(Kind::Where, sold, 0, 0);
    assert(a.text == "Tharynn Bouden sells it in Elwynn Forest. also Defias Pillager in Westfall (30%)" && a.told == 2);
    ItemFacts crafted;
    crafted.name = "[Bolt of Linen Cloth]";
    crafted.sources.push_back({From::Craft, "Tailoring", "", 0.0f, 0, 0, 0, false});
    assert(AnswerItem(Kind::Where, crafted, 0, 0).text == "crafted with Tailoring");
    assert(AnswerItem(Kind::Farm, crafted, 0, 0).text == "you dont farm it, crafted with Tailoring");

    // Nothing in the database: said plainly, never invented.
    ItemFacts unknown;
    assert(AnswerItem(Kind::Where, unknown, 0, 0).text == "no idea, sorry");
    ItemFacts sourceless;
    sourceless.name = "[Odd Thing]";
    assert(AnswerItem(Kind::Where, sourceless, 0, 0).text == "no idea, sorry");
    assert(AnswerItem(Kind::Farm, sourceless, 0, 0).text == "no idea, sorry");
    assert(AnswerItem(Kind::WhatFor, sourceless, 0, 0).text == "no idea, sorry");

    // What an item is for: the quest that needs it, what it makes, its set; else its kind alone.
    ItemFacts portals;
    portals.name = "[Two of Portals]";
    portals.makes = {"[Portals Deck]"};
    assert(AnswerItem(Kind::WhatFor, portals, 0, 0).text == "its used to make [Portals Deck]");
    assert(AnswerItem(Kind::WhatFor, item, 0, 0).text == "just a trade good, nothing special that i know of");
    item.neededFor = {"[A Quest]"};
    item.makes = {"[Linen Bandage]", "[Bolt of Linen Cloth]"};
    assert(AnswerItem(Kind::WhatFor, item, 0, 0).text ==
           "a trade good. you need it for the quest [A Quest]. its used to make [Linen Bandage] and "
           "[Bolt of Linen Cloth]");

    // Quests: the chain before it and what else it needs, or "none".
    QuestFacts q;
    q.name = "[The Defias Brotherhood]";
    assert(AnswerQuest(Kind::Prereqs, q, 0).text == "none, you can just pick it up");
    q.minLevel = 14;
    q.level = 18;
    q.needs = {"level 14"};
    assert(AnswerQuest(Kind::Prereqs, q, 0).text == "no quests before it, you need level 14");
    q.before = {"[Red Leather Bandanas]", "[The Defias Brotherhood I]"};
    assert(AnswerQuest(Kind::Prereqs, q, 0).text ==
           "you need [Red Leather Bandanas] then [The Defias Brotherhood I] first, and level 14");
    q.anyOfBefore = true;
    assert(AnswerQuest(Kind::Prereqs, q, 0).text ==
           "you need one of [Red Leather Bandanas] or [The Defias Brotherhood I] first, and level 14");
    assert(AnswerQuest(Kind::Level, q, 0).text == "you need level 14, its a level 18 quest");
    assert(AnswerQuest(Kind::Giver, q, 0).text == "not sure who gives it, sorry");
    q.giver = "Gryan Stoutmantle";
    q.giverZone = "Westfall";
    assert(AnswerQuest(Kind::Giver, q, 0).text == "Gryan Stoutmantle in Westfall gives it");
    assert(AnswerQuest(Kind::Prereqs, QuestFacts(), 0).text == "no idea, sorry");

    // The facts as sentences, for a language model: the same facts, and a plain "not in the database".
    std::string const text = FactsText(sold);
    assert(text.find("1) Tharynn Bouden sells it in Elwynn Forest.") != std::string::npos);
    assert(text.find("2) Defias Pillager in Westfall (30%), level 14-15, 60 of them spawn.") != std::string::npos);
    assert(FactsText(unknown).find("not in the database") != std::string::npos);
    assert(FactsText(q).find("one of them is enough") != std::string::npos);
    assert(FactsText(q).find("Given by Gryan Stoutmantle in Westfall.") != std::string::npos);
    return 0;
}
