/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COAPERMANENT_H
#define _PLAYERBOT_COAPERMANENT_H

#include "CoaPermanentRules.h"
#include "Define.h"

#include <string>
#include <vector>

class ChatHandler;
class Player;

// CoA home (emeria/coa-home-server#107): the permanent bots and the themed guilds, read from
// playerbots_permanent_bots and playerbots_themed_guilds and kept in memory. A permanent bot is still a random
// bot (same account, same AI); the places that rebuild, move, delete or log out random bots ask here first.
// AiPlayerbot.Permanent.Enable = 0 makes every answer "no". Safe to read from the map update threads.
namespace CoaPermanent
{
// Reads both tables again. Called at startup and by "playerbots rndbot reload" (PlayerbotAIConfig::Initialize).
void Load();

bool IsPermanent(uint32 guidLow);
bool IsPermanent(Player const* bot);
CoaPermanentRules::Role RoleOf(uint32 guidLow);

bool IsThemed(uint32 guildId);

// A themed guild's row. theme None: the guild has no theme.
struct GuildTheme
{
    CoaPermanentRules::Theme theme = CoaPermanentRules::Theme::None;
    bool openToRandom = false;
    uint32 minLevel = 0;
    uint32 maxLevel = 0;
    std::vector<uint8> races;  // #184: the only races the guild takes; empty: every race
    uint32 maxMembers = 0;     // #184: the guild's own size; 0: none of its own
    std::vector<uint8> classes;  // #255: the only classes ".playerbots theme fill" picks; empty: every class
};
GuildTheme ThemeOf(uint32 guildId);
// #255: keep a guild's theme or a bot's role in memory after the command that wrote its row (CoaGuildMaker).
void SetTheme(uint32 guildId, GuildTheme const& theme);
void SetPermanent(uint32 guidLow, CoaPermanentRules::Role role);

// Whether a character of that race may be in the guild (#184). True for a guild with no theme or no race list.
bool RaceAllowed(uint32 guildId, uint8 race);
// The ids of the guilds with that theme.
std::vector<uint32> GuildsOf(CoaPermanentRules::Theme theme);

// Whether a random bot without a guild may be put in this guild (PlayerbotGuildMgr::AssignToGuild).
bool MayAssign(uint32 guildId, Player* bot);

// The leaders and officers: the bots that stay in the world while a real player is online.
std::vector<uint32> KeptOnline();
// Every permanent bot's guid as "1,2,3" for an SQL IN list; empty when there is none.
std::string GuidList();

// .playerbots permanent add <name or guid> [leader|officer|member] | remove <name or guid> | list
bool HandlePermanentCommand(ChatHandler* handler, char const* args);
// .playerbots theme set "<guild>" <raid|leveling|merchant|pvp> [open 0|1] [min level] [max level]
//                 | races "<guild>" <30,31|none> | size "<guild>" <members, 0 for none>
//                 | classes "<guild>" <1,2|none> | open "<guild>" <0|1>
//                 | create ... | fill "<guild>" (CoaGuildMaker.h)
//                 | clear "<guild>" | list
bool HandleThemeCommand(ChatHandler* handler, char const* args);
}  // namespace CoaPermanent

#endif
