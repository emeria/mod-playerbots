#include "CoaLevelingGuildRules.h"

#include <cassert>

int main()
{
    using namespace CoaLevelingGuildRules;
    using CoaPermanentRules::FitsTheme;

    // Without a max_level the guild is for characters under 30.
    assert(LevelingTop(0) == 29 && LevelingTop(40) == 40);
    assert(InRange(1, 0, 0) && InRange(29, 0, 0) && !InRange(30, 0, 0));
    assert(InRange(35, 10, 40) && !InRange(9, 10, 40) && !InRange(41, 10, 40));
    // Random bots are put in an open leveling guild by the same range.
    assert(FitsTheme(Theme::Leveling, 29, 0, 0, 60, 0) && !FitsTheme(Theme::Leveling, 30, 0, 0, 60, 0));
    assert(FitsTheme(Theme::Leveling, 40, 0, 40, 60, 0) && !FitsTheme(Theme::Leveling, 9, 10, 40, 60, 0));

    // A leveling guild's officer takes players of its range only; the other themes and plain guilds take anyone.
    assert(MayRecruit(Theme::Leveling, 12, 0, 0) && !MayRecruit(Theme::Leveling, 30, 0, 0));
    assert(MayRecruit(Theme::None, 60, 0, 0) && MayRecruit(Theme::Raid, 12, 0, 0));
    // It answers a player of its range before the other guilds do.
    assert(AnswersFirst(Theme::Leveling, 12, 0, 0) && !AnswersFirst(Theme::Leveling, 45, 0, 0));
    assert(!AnswersFirst(Theme::None, 12, 0, 0) && !AnswersFirst(Theme::Merchant, 12, 0, 0));

    // A random-bot member above the range leaves. A real player, a permanent bot and the leader stay.
    assert(MemberLeaves(Theme::Leveling, true, false, false, 30, 0));
    assert(!MemberLeaves(Theme::Leveling, true, false, false, 29, 0));
    assert(!MemberLeaves(Theme::Leveling, false, false, false, 60, 0));
    assert(!MemberLeaves(Theme::Leveling, true, true, false, 60, 0));
    assert(!MemberLeaves(Theme::Leveling, true, false, true, 60, 0));
    assert(MemberLeaves(Theme::Leveling, true, false, false, 41, 40) && !MemberLeaves(Theme::Leveling, true, false, false, 40, 40));
    assert(!MemberLeaves(Theme::Raid, true, false, false, 60, 0) && !MemberLeaves(Theme::None, true, false, false, 60, 0));

    assert(Rested(0, 1000, 3600) && Rested(1000, 4600, 3600) && !Rested(1000, 4599, 3600));

    // The helper is near the player's level.
    assert(HelperFits(10, 12) && !HelperFits(9, 12) && HelperFits(17, 12) && !HelperFits(18, 12));
    assert(HelperFits(1, 1) && HelperFits(1, 3));

    // The group offer: a player of the range, alone, a helper that fits, and not asked a moment ago.
    assert(MayOfferGroup(12, 0, 0, 13, false, 0, 1000, 3600));
    assert(!MayOfferGroup(30, 0, 0, 30, false, 0, 1000, 3600));
    assert(!MayOfferGroup(12, 0, 0, 13, true, 0, 1000, 3600));
    assert(!MayOfferGroup(12, 0, 0, 25, false, 0, 1000, 3600));
    assert(!MayOfferGroup(12, 0, 0, 13, false, 900, 1000, 3600));

    // The guild offer: a player of the range with no guild and no invitation waiting.
    assert(MayOfferGuild(8, 0, 0, false, false, 0, 1000, 3600));
    assert(!MayOfferGuild(8, 0, 0, true, false, 0, 1000, 3600));
    assert(!MayOfferGuild(8, 0, 0, false, true, 0, 1000, 3600));
    assert(!MayOfferGuild(31, 0, 0, false, false, 0, 1000, 3600));
    assert(!MayOfferGuild(8, 0, 0, false, false, 900, 1000, 3600));

    assert(OfferOpen(1000, 1000) && OfferOpen(1000, 1180) && !OfferOpen(1000, 1181) && !OfferOpen(1000, 999));

    // The whisper back.
    assert(ParseReply("yes") == Reply::Yes && ParseReply("Yes!") == Reply::Yes && ParseReply(" ok ") == Reply::Yes);
    assert(ParseReply("yes please") == Reply::Yes && ParseReply("oui") == Reply::Yes && ParseReply("d'accord") == Reply::Yes);
    assert(ParseReply("no") == Reply::No && ParseReply("No thanks.") == Reply::No && ParseReply("non merci") == Reply::No);
    assert(ParseReply("") == Reply::None && ParseReply("what guild?") == Reply::None);
    assert(ParseReply("yes but where are you") == Reply::None && ParseReply("?") == Reply::None);

    return 0;
}
