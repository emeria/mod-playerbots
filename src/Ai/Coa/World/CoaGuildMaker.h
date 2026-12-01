/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COAGUILDMAKER_H
#define _PLAYERBOT_COAGUILDMAKER_H

#include <string>
#include <vector>

class ChatHandler;

// CoA home (emeria/coa-home-server#255): a themed bot guild made and filled by one command, for GmPanel's Guilds tab
// and the console. The fill keeps one class and named build per member and repeats a pair only once every pair
// the bots can take is used (CoaGuildRosterRules.h).
//
//   .playerbots theme create "<name>" <alliance|horde> <raid|leveling|merchant|pvp> [size] [min level] [max level]
//                            [races] [classes] [open 0|1]
//       races and classes are ids with commas between them ("2,8"), or "any". size 10 when not given, levels 0
//       for no limit. The guild is closed to the server's own fill unless open is 1. An online random bot of the
//       side, the races and the classes leads it and is made permanent; then the guild is filled to its size.
//   .playerbots theme fill "<name>"
//       fills a themed guild again to its size, with its races and classes. A guild with no races keeps to its
//       leader's side.
namespace CoaGuildMaker
{
constexpr char const* CREATE_USAGE =
    "Usage: .playerbots theme create \"<name>\" <alliance|horde> <raid|leveling|merchant|pvp> [size] [min level] "
    "[max level] [races 2,8|any] [classes 1,4|any] [open 0|1] | fill \"<name>\"";

// `words` is the command split by CoaPermanentRules::Words; words[0] is "create" or "fill". Both always answer.
bool HandleCreate(ChatHandler* handler, std::vector<std::string> const& words);
bool HandleFill(ChatHandler* handler, std::vector<std::string> const& words);
}  // namespace CoaGuildMaker

#endif
