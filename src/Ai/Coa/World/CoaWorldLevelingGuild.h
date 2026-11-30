/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

// CoA home (emeria/coa-home-server#107): the guild theme "leveling" (CoaWorldLevelingGuild.cpp).

#ifndef PLAYERBOTS_COAWORLDLEVELINGGUILD_H
#define PLAYERBOTS_COAWORLDLEVELINGGUILD_H

#include <string>

class Player;

// A real player's whisper to a bot: "yes" or "no" to that bot's offer to group or to join its leveling guild.
// True: taken. Any thread.
bool CoaWorldLevelingGuildWhisper(Player* player, Player* bot, std::string const& msg);

#endif
