/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef _PLAYERBOT_COAGUILDTALK_H
#define _PLAYERBOT_COAGUILDTALK_H

#include <string>

class Player;

// CoA home (emeria/coa-home-server#186): the talk style of a bot's guild, put on a line the bot is about to say
// in guild chat, in a channel, or out loud (PlayerbotAI::SayToGuild, SayToWorldNow, SayToChannelNow, Say, Yell).
// Party, raid and whisper lines are left alone: they carry answers and orders a player or an addon reads.
// Safe to call from the map update threads.
namespace CoaGuildTalk
{
// The line as the bot says it: with a murloc sound now and then for a member of a Murloc tribe
// (AiPlayerbot.CoaGuildTalk.MurlocChance, AiPlayerbot.CoaGuildTalk.MurlocRaces), the line itself for anyone else.
std::string Styled(Player* bot, std::string const& text);
}

#endif
