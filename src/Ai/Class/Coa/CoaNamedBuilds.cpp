/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "CoaNamedBuilds.h"

#include "AscensionCoATalentData.h"
#include "AscensionCustomClassData.h"
#include "AscensionSpecialization.h"
#include "CoaDbCheck.h"
#include "CoaNamedBuildRules.h"
#include "CoaSpecialization.h"
#include "DatabaseEnv.h"
#include "Log.h"
#include "Player.h"
#include "PlayerbotFactory.h"
#include "Playerbots.h"
#include "RandomPlayerbotMgr.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <mutex>

namespace
{
// The bot's choice in its value store: value 1 and the build's key as data, kept for good.
constexpr char const* CHOICE_KEY = "coa_named_build";
// Value 1 while the choice was made with the bot offline and waits for its next login (emeria/coa-home-server#244).
constexpr char const* PENDING_KEY = "coa_named_build_pending";
// A bot of a CoA class has no specialization, and no talents, below this level.
constexpr uint32 SPECIALIZATION_LEVEL = 10;

using Builds = std::vector<CoaNamedBuild>;
std::mutex buildsLock;
std::shared_ptr<Builds const> loadedBuilds;

std::shared_ptr<Builds const> ReadBuilds()
{
    auto builds = std::make_shared<Builds>();
    // A missing or old table would abort the server on the query: without it there are no named builds, one
    // error line says so, and every bot keeps its level build.
    if (!CoaDbCheck::Require("CoA named builds", "playerbots_coa_named_builds",
                             {"build_key", "class", "spec", "spec_name", "name", "author", "roles", "talents"}))
        return builds;

    QueryResult result = PlayerbotsDatabase.Query(
        "SELECT build_key, class, spec, spec_name, name, author, roles, talents FROM playerbots_coa_named_builds "
        "ORDER BY class, spec, build_key");
    if (!result)
        return builds;

    do
    {
        Field* fields = result->Fetch();
        CoaNamedBuild build;
        build.key = fields[0].Get<std::string>();
        build.classId = fields[1].Get<uint8>();
        build.specId = fields[2].Get<uint16>();
        build.specName = fields[3].Get<std::string>();
        build.name = fields[4].Get<std::string>();
        build.author = fields[5].Get<std::string>();
        build.roles = fields[6].Get<std::string>();
        for (CoaNamedBuildRules::Talent const& talent : CoaNamedBuildRules::ParseTalents(fields[7].Get<std::string>()))
            build.talents.emplace_back(talent.EntryId, talent.Rank);
        if (!CoaNamedBuildRules::ValidKey(build.key) || !build.classId || !build.specId || build.talents.empty())
        {
            LOG_ERROR("playerbots", "coa: named build '{}' left out (key, class, specialization or talents missing)", build.key);
            continue;
        }
        builds->push_back(std::move(build));
    } while (result->NextRow());
    return builds;
}

std::shared_ptr<Builds const> AllBuilds()
{
    std::lock_guard<std::mutex> guard(buildsLock);
    if (!loadedBuilds)
        loadedBuilds = ReadBuilds();
    return loadedBuilds;
}

std::string ChosenKey(Player* bot)
{
    uint32 const guid = bot->GetGUID().GetCounter();
    return sRandomPlayerbotMgr.GetValue(guid, CHOICE_KEY) ? sRandomPlayerbotMgr.GetData(guid, CHOICE_KEY) : "";
}

// A key as typed: no spaces around it, lower case.
std::string Normalized(std::string key)
{
    key.erase(0, key.find_first_not_of(' '));
    key.erase(key.find_last_not_of(' ') + 1);
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return key;
}

std::string Described(CoaNamedBuild const& build)
{
    return build.key + " | " + build.specName + " | " + build.name + " | " + build.author;
}

// The talents the bot holds of the build now, and how many the build has: "31/52".
std::string Progress(Player* bot, CoaNamedBuild const& build)
{
    uint32 held = 0;
    for (std::pair<uint32, uint8> const& talent : build.talents)
        if (GetAscensionTalentRank(bot, talent.first) > 0)
            ++held;
    return std::to_string(held) + "/" + std::to_string(build.talents.size());
}
}  // namespace

uint32 LoadCoaNamedBuilds()
{
    std::shared_ptr<Builds const> builds = ReadBuilds();
    std::lock_guard<std::mutex> guard(buildsLock);
    loadedBuilds = builds;
    return uint32(builds->size());
}

bool CoaNamedBuildOf(Player* bot, CoaNamedBuild& build)
{
    if (!bot || !IsAscensionCustomClassId(bot->getClass()))
        return false;
    std::string const key = ChosenKey(bot);
    if (key.empty())
        return false;
    std::shared_ptr<Builds const> builds = AllBuilds();
    auto const found = std::find_if(builds->begin(), builds->end(), [&key](CoaNamedBuild const& b) { return b.key == key; });
    if (found == builds->end() || found->classId != bot->getClass())
        return false;
    build = *found;
    return true;
}

bool CoaNamedBuildRanks(Player* bot, uint32 specializationId, std::vector<std::pair<uint32, uint8>>& ranks)
{
    CoaNamedBuild build;
    if (!CoaNamedBuildOf(bot, build) || build.specId != specializationId)
        return false;

    std::vector<CoaNamedBuildRules::Talent> wanted;
    for (auto const& [entryId, rank] : build.talents)
        wanted.push_back({ entryId, rank });

    uint8 const classId = bot->getClass();
    auto const entryOf = [classId, specializationId](std::uint32_t entryId, CoaNamedBuildRules::Entry& out)
    {
        AscensionCompatData::CoATalentEntry const* entry = FindCoaEntry(entryId);
        // Only what the bot may hold: its class, and its class tree or this specialization's tree.
        if (!entry || entry->ClassId != classId || (entry->SpecId && entry->SpecId != specializationId))
            return false;
        out.MaxRank = entry->SpellCount;
        out.AECost = entry->AECost;
        out.TECost = entry->TECost;
        out.RequiredLevel = entry->RequiredLevel;
        out.Required = entry->RequiredEntryIds;
        out.TabAE = entry->TabAEInvestment;
        out.TabTE = entry->TabTEInvestment;
        return true;
    };

    uint32 classBudget = 0, specBudget = 0;
    AscensionCompatData::GetCoATalentBudget(classId, bot->GetLevel(), classBudget, specBudget);

    ranks.clear();
    for (CoaNamedBuildRules::Talent const& talent :
         CoaNamedBuildRules::RanksAtLevel(wanted, entryOf, bot->GetLevel(), classBudget, specBudget))
        ranks.emplace_back(talent.EntryId, talent.Rank);
    return true;
}

std::vector<std::string> CoaNamedBuildCommand(Player* bot, std::string const& args)
{
    std::vector<std::string> lines;
    if (!bot || !IsAscensionCustomClassId(bot->getClass()))
    {
        lines.push_back("coa build: not a Conquest of Azeroth class");
        return lines;
    }

    std::string const key = Normalized(args);
    std::shared_ptr<Builds const> builds = AllBuilds();
    char const* className = CoaClassName(bot->getClass());
    uint32 const guid = bot->GetGUID().GetCounter();

    if (key.empty())
    {
        std::string const chosen = ChosenKey(bot);
        uint32 count = 0;
        for (CoaNamedBuild const& build : *builds)
            if (build.classId == bot->getClass())
                ++count;
        lines.push_back(std::string("coa builds for ") + (className ? className : "this class") + ": " + std::to_string(count));
        bool has = false;
        for (CoaNamedBuild const& build : *builds)
        {
            if (build.classId != bot->getClass())
                continue;
            has = has || build.key == chosen;
            lines.push_back(CoaNamedBuildRules::ListLine(build.key, build.specName, build.name, build.author, build.key == chosen));
        }
        if (!has)
            lines.push_back("coa build: none (level build)");
        return lines;
    }

    if (key == "none")
    {
        sRandomPlayerbotMgr.SetPermanentValue(guid, CHOICE_KEY, 0);
        sRandomPlayerbotMgr.SetPermanentValue(guid, PENDING_KEY, 0);
        // A random bot goes back to its level build at once; an alt keeps the talents it has.
        if (sRandomPlayerbotMgr.IsRandomBot(bot))
            ApplyCoaTalents(bot);
        lines.push_back("coa build: none (level build)");
        return lines;
    }

    auto const found = std::find_if(builds->begin(), builds->end(), [&key](CoaNamedBuild const& b) { return b.key == key; });
    if (!CoaNamedBuildRules::ValidKey(key) || found == builds->end())
    {
        lines.push_back("coa build: no build called '" + key + "'");
        return lines;
    }
    if (found->classId != bot->getClass())
    {
        char const* other = CoaClassName(found->classId);
        lines.push_back("coa build: " + key + " is a " + (other ? other : "another class's") + " build, not a " +
                        (className ? className : "build of this class"));
        return lines;
    }

    return ApplyCoaNamedBuild(bot, *found);
}

std::vector<std::string> ApplyCoaNamedBuild(Player* bot, CoaNamedBuild const& build)
{
    std::vector<std::string> lines;
    uint32 const guid = bot->GetGUID().GetCounter();
    bool const randomBot = sRandomPlayerbotMgr.IsRandomBot(bot);
    CoaRole const before = GetCoaRole(bot);
    sRandomPlayerbotMgr.SetPermanentValue(guid, CHOICE_KEY, 1, build.key);
    // Whatever was waiting for the next login is settled now.
    sRandomPlayerbotMgr.SetPermanentValue(guid, PENDING_KEY, 0);

    if (bot->GetLevel() < SPECIALIZATION_LEVEL)
    {
        lines.push_back("coa build: " + Described(build));
        lines.push_back("coa build: kept for level " + std::to_string(SPECIALIZATION_LEVEL) + ", when the specialization opens");
        return lines;
    }

    if (GetAscensionActiveSpecialization(bot) != build.specId && !SwitchAscensionSpecialization(bot, build.specId))
    {
        sRandomPlayerbotMgr.SetPermanentValue(guid, CHOICE_KEY, 0);
        lines.push_back("coa build: cannot switch to " + build.specName);
        return lines;
    }

    // A random bot is brought to the build as it stands at its level, talents of the old one taken away. An alt
    // only spends the points it has free along the build: what its owner chose stays.
    if (randomBot)
        ApplyCoaTalents(bot);
    else
        SpendCoaTalentPoints(bot);

    // Only a random bot's gear is the bot's to change: an alt keeps what its owner gave it.
    if (randomBot && GetCoaRole(bot) != before && PlayerbotFactory::MayGearItself(bot))
        PlayerbotFactory(bot, bot->GetLevel()).InitEquipment(true);
    if (PlayerbotAI* botAI = GET_PLAYERBOT_AI(bot))
        botAI->ResetStrategies();

    lines.push_back("coa build: " + Described(build));
    lines.push_back("coa build: talents " + Progress(bot, build) + " at level " + std::to_string(uint32(bot->GetLevel())));
    return lines;
}

std::vector<std::string> CoaNamedBuildForOffline(uint32 guid, uint8 classId, std::string const& args)
{
    std::vector<std::string> lines;
    if (!IsAscensionCustomClassId(classId))
    {
        lines.push_back("coa build: not a Conquest of Azeroth class");
        return lines;
    }
    std::string const key = Normalized(args);
    if (key == "none")
    {
        // The level build is what the login brings a random bot to anyway.
        sRandomPlayerbotMgr.SetPermanentValue(guid, CHOICE_KEY, 0);
        sRandomPlayerbotMgr.SetPermanentValue(guid, PENDING_KEY, 0);
        lines.push_back("coa build: none (level build)");
        return lines;
    }

    std::shared_ptr<Builds const> builds = AllBuilds();
    auto const found = std::find_if(builds->begin(), builds->end(), [&key](CoaNamedBuild const& b) { return b.key == key; });
    if (!CoaNamedBuildRules::ValidKey(key) || found == builds->end())
    {
        lines.push_back("coa build: no build called '" + key + "'");
        return lines;
    }
    if (found->classId != classId)
    {
        char const* other = CoaClassName(found->classId);
        char const* className = CoaClassName(classId);
        lines.push_back("coa build: " + key + " is a " + (other ? other : "another class's") + " build, not a " +
                        (className ? className : "build of this class"));
        return lines;
    }

    sRandomPlayerbotMgr.SetPermanentValue(guid, CHOICE_KEY, 1, found->key);
    sRandomPlayerbotMgr.SetPermanentValue(guid, PENDING_KEY, 1);
    lines.push_back("coa build: " + Described(*found));
    lines.push_back("coa build: kept for next login");
    return lines;
}

void ApplyPendingCoaNamedBuild(Player* bot)
{
    if (!bot)
        return;
    uint32 const guid = bot->GetGUID().GetCounter();
    if (!sRandomPlayerbotMgr.GetValue(guid, PENDING_KEY))
        return;

    std::string const key = ChosenKey(bot);
    std::shared_ptr<Builds const> builds = AllBuilds();
    auto const found = std::find_if(builds->begin(), builds->end(), [&key](CoaNamedBuild const& b) { return b.key == key; });
    bool const known = !key.empty() && found != builds->end();
    switch (CoaNamedBuildRules::PendingBuildAtLogin(known, known && found->classId == bot->getClass(), bot->GetLevel(),
                                                    SPECIALIZATION_LEVEL))
    {
        case CoaNamedBuildRules::PendingAtLogin::Drop:
            sRandomPlayerbotMgr.SetPermanentValue(guid, CHOICE_KEY, 0);
            sRandomPlayerbotMgr.SetPermanentValue(guid, PENDING_KEY, 0);
            LOG_INFO("playerbots", "coa build: {} logged in with the build '{}' pending, which is gone or of another "
                     "class: dropped", bot->GetName(), key);
            return;
        case CoaNamedBuildRules::PendingAtLogin::WaitForLevel:
            sRandomPlayerbotMgr.SetPermanentValue(guid, PENDING_KEY, 0);
            return;
        case CoaNamedBuildRules::PendingAtLogin::Apply:
        {
            std::vector<std::string> const lines = ApplyCoaNamedBuild(bot, *found);
            LOG_INFO("playerbots", "coa build: {} took its pending build at login: {}", bot->GetName(),
                     lines.empty() ? key : lines.back());
            return;
        }
    }
}
