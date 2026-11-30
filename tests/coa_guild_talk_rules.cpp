// A guild's talk style (emeria/coa-home-server#186): which guild is a Murloc tribe, and how a murloc sound is
// mixed into a line.
#include "CoaGuildTalkRules.h"

#include <cassert>
#include <string>
#include <vector>

int main()
{
    using namespace CoaGuildTalk;

    std::vector<std::uint8_t> const murlocs = { 30, 31 };

    // A tribe: a race list, all of it Murloc races.
    assert(IsMurlocGuild({ 30 }, murlocs));
    assert(IsMurlocGuild({ 31, 30 }, murlocs));
    assert(!IsMurlocGuild({}, murlocs));          // no race list: every race, not a tribe
    assert(!IsMurlocGuild({ 30, 1 }, murlocs));   // takes humans too
    assert(!IsMurlocGuild({ 30 }, {}));           // the setting is empty: the style is off

    assert(HasMurlocSound("Mrgl! on my way"));
    assert(HasMurlocSound("we go, RWLRWL"));
    assert(!HasMurlocSound("on my way"));

    std::string const line = "On my way. Hold the flag!";

    // The share of lines is the chance: a roll at or above it leaves the line alone.
    assert(WithMurlocSound(line, 25, 25, 0) == line);
    assert(WithMurlocSound(line, 25, 99, 3) == line);
    assert(WithMurlocSound(line, 0, 0, 0) == line);
    assert(WithMurlocSound(line, 100, 99, 0) != line);

    // In front, between two sentences, at the end.
    assert(WithMurlocSound(line, 100, 0, 0) == "Mrgl! On my way. Hold the flag!");
    assert(WithMurlocSound(line, 100, 0, 5 + 1) == "On my way. Mrglgl! Hold the flag!");
    assert(WithMurlocSound(line, 100, 0, 10 + 2) == "On my way. Hold the flag! Rwlrwl!");
    assert(WithMurlocSound("need a healer for deadmines", 100, 0, 10) == "need a healer for deadmines, mrgl.");
    // One sentence: nothing to go between, so the end.
    assert(WithMurlocSound("need a healer", 100, 0, 5) == "need a healer, mrgl.");

    // Every pick keeps the whole line, adds one sound, and stays a line the client takes.
    std::vector<std::string> const lines = {
        line, "gg", "anyone for Stockades?", "WTS |cff1eff00|Hitem:2589:0:0:0|h[Linen Cloth. Fine]|h|r x20",
        std::string(240, 'a') + " ok",
    };
    for (std::string const& text : lines)
        for (std::uint32_t pick = 0; pick < 30; ++pick)
        {
            std::string const out = WithMurlocSound(text, 100, 0, pick);
            assert(out.size() > text.size());
            assert(out.size() <= MaxLine);
            assert(HasMurlocSound(out));
            // The line's own words are all there, in one piece or in two around the sound.
            bool const whole = out.find(text) != std::string::npos;
            bool const split = text.find('|') == std::string::npos && out.find(text.substr(0, 2)) == 0 &&
                               out.size() >= 2 && out.compare(out.size() - 2, 2, text.substr(text.size() - 2)) == 0;
            assert(whole || split);
            // A link is never cut.
            if (text.find('|') != std::string::npos)
                assert(whole);
        }

    // Left alone: a line that already has a sound, a command, a line with no word, a line with no room.
    assert(WithMurlocSound("Mrglgl, we fight", 100, 0, 0) == "Mrglgl, we fight");
    assert(WithMurlocSound(".playerbots coa raid 25", 100, 0, 0) == ".playerbots coa raid 25");
    assert(WithMurlocSound("/join World", 100, 0, 0) == "/join World");
    assert(WithMurlocSound("", 100, 0, 0).empty());
    assert(WithMurlocSound("?", 100, 0, 0) == "?");
    assert(WithMurlocSound("1 2 3", 100, 0, 0) == "1 2 3");
    assert(WithMurlocSound(std::string(250, 'a'), 100, 0, 0) == std::string(250, 'a'));
    return 0;
}
