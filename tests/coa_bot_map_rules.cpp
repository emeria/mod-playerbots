#include "CoaBotMapRules.h"

#include <cassert>

using namespace CoaBotMap;

int main()
{
    assert(ParseRequest("SQBW\tMAP?") == Request::Bots);
    assert(ParseRequest("SQBW\tMAP?\tZ") == Request::BotsZones);
    assert(ParseRequest("SQBW\tMAP") == Request::None);
    assert(ParseRequest("SQBW\tMAP?\tX") == Request::None);
    assert(ParseRequest("SQBA\tMAP?") == Request::None);
    assert(ParseRequest("") == Request::None);

    assert(Field("") == "-");
    assert(Field("A\tB") == "AB");
    assert(Field("abcdefghij", 4) == "abcd");

    State s;
    assert(std::string(DoingWord(s)) == "world");
    s.resting = true;
    assert(std::string(DoingWord(s)) == "rest");
    s.mounted = true;
    assert(std::string(DoingWord(s)) == "travel");
    s.dungeon = true;
    assert(std::string(DoingWord(s)) == "dungeon");
    s.raid = true;
    assert(std::string(DoingWord(s)) == "raid");
    s.onTaxi = true;
    assert(std::string(DoingWord(s)) == "taxi");
    s.fighting = true;
    assert(std::string(DoingWord(s)) == "fight");
    s.battleground = true;
    assert(std::string(DoingWord(s)) == "bg");
    s.arena = true;
    assert(std::string(DoingWord(s)) == "arena");
    s.dead = true;
    assert(std::string(DoingWord(s)) == "dead");

    assert(Yards(10.4f) == "10");
    assert(Yards(10.6f) == "11");
    assert(Yards(-8949.6f) == "-8950");

    Bot b;
    b.name = "Tianor";
    b.level = 42;
    b.classId = 1;
    b.className = "Warrior";
    b.map = 0;
    b.x = -8949.6f;
    b.y = -132.4f;
    b.zone = 12;
    b.inGroup = true;
    assert(BotLine(b) == "MAPB\tTianor\t42\t1\tWarrior\t0\t-8950\t-132\t12\tworld\tg");
    b.inGroup = false;
    b.className = "";
    b.state.fighting = true;
    assert(BotLine(b) == "MAPB\tTianor\t42\t1\t-\t0\t-8950\t-132\t12\tfight\ta");
    assert(std::string(PREFIX).size() + BotLine(b).size() <= 255);

    assert(ZoneLines({}).empty());
    assert(ZoneLines({{0, 5}}).empty());
    auto one = ZoneLines({{12, 3}, {40, 9}, {0, 4}, {85, 0}});
    assert(one.size() == 1 && one[0] == "MAPZ\t40:9,12:3");

    std::map<std::uint32_t, std::uint32_t> many;
    for (std::uint32_t z = 1; z <= 300; ++z)
        many[z * 100] = 1000 + z;
    auto lines = ZoneLines(many);
    assert(lines.size() > 1);
    std::size_t items = 0;
    for (auto const& line : lines)
    {
        assert(line.size() <= MAX_LINE);
        assert(line.rfind("MAPZ\t", 0) == 0);
        items += 1;
        for (char c : line)
            if (c == ',')
                ++items;
    }
    assert(items == MAX_ZONES);
    assert(lines[0].rfind("MAPZ\t30000:1300,", 0) == 0);  // the busiest first

    assert(Allowed(0, 5));
    assert(!Allowed(1000, 2999));
    assert(Allowed(1000, 3000));
    assert(ZonesStale(0, 1));
    assert(!ZonesStale(1000, 30999));
    assert(ZonesStale(1000, 31000));
    return 0;
}
