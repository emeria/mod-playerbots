/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COANAMEDBUILDS_H
#define _PLAYERBOT_COANAMEDBUILDS_H

// CoA home (emeria/coa-home-server#134): named builds for the 21 CoA classes, Ascension Sidekick's sample builds
// (the friends' site's builds.json, written into playerbots_coa_named_builds by tools/gen-coa-named-builds.mjs).
// A bot given one plays its specialization and holds its talents in place of the level build compiled into the
// module (CoaLevelBuildData.h), at every level. The choice is kept with the bot, so it is there after a restart.
//
//   .playerbots coa build [<key>|none|reload]   game masters, on the selected bot
//   .playerbots coa build guid <guid> [<key>|none]   the same by guid, also from the console; an offline random
//                                                    bot takes the build at its next login
//   coabuild [<key>|none]                       whispered or said in the group by the bot's master

#include "Define.h"

#include <string>
#include <utility>
#include <vector>

class Player;

struct CoaNamedBuild
{
    std::string key;        // "tinker/invention/leveling", the build's id on the site
    uint8 classId = 0;
    uint16 specId = 0;
    std::string specName;
    std::string name;
    std::string author;
    std::string roles;      // "Healer, Support", as the site shows them
    std::vector<std::pair<uint32, uint8>> talents;  // entry and its last rank
};

// Reads playerbots_coa_named_builds again. Returns the number of builds.
uint32 LoadCoaNamedBuilds();

// The build the bot was given, when it is still in the table and of the bot's class. False otherwise.
bool CoaNamedBuildOf(Player* bot, CoaNamedBuild& build);

// For the talent code: when the bot has a named build of this specialization, the ranks it holds of it at its
// level, in the order they are taken, and true. False: the level build applies.
bool CoaNamedBuildRanks(Player* bot, uint32 specializationId, std::vector<std::pair<uint32, uint8>>& ranks);

// The command and the whisper. `args` empty: the builds of the bot's class and which one it has. A key: the bot
// takes that build (its specialization, its talents, and for a random bot whose role changed, its gear).
// "none": back to the level build. Returns the lines of the answer.
std::vector<std::string> CoaNamedBuildCommand(Player* bot, std::string const& args);

// The bot takes `build`, which is of its class: the choice is kept, then its specialization and its talents follow
// (under level 10 only the choice). Clears a build waiting for the next login. Returns the lines of the answer.
std::vector<std::string> ApplyCoaNamedBuild(Player* bot, CoaNamedBuild const& build);

// emeria/coa-home-server#244: for a random bot that is offline, by its guid and class. A key of its class is kept as
// its build with a flag, and the bot takes it at its next login ("kept for next login"); "none" gives the level
// build back. Returns the lines of the answer.
std::vector<std::string> CoaNamedBuildForOffline(uint32 guid, uint8 classId, std::string const& args);

// At a random bot's login: the build it was given while offline, if one waits (see CoaNamedBuildRules::PendingAtLogin).
void ApplyPendingCoaNamedBuild(Player* bot);

#endif
