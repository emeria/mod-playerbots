/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "CoaGuildTalk.h"

#include "CoaGuildTalkRules.h"
#include "CoaPermanent.h"
#include "Config.h"
#include "Player.h"
#include "Random.h"

std::string CoaGuildTalk::Styled(Player* bot, std::string const& text)
{
    if (!bot || !bot->GetGuildId() || text.empty())
        return text;

    // Read on every line, so that ".reload config" changes the share at once. 0 turns the style off.
    uint32 const chance = sConfigMgr->GetOption<uint32>("AiPlayerbot.CoaGuildTalk.MurlocChance", 25, false);
    if (!chance)
        return text;

    CoaPermanent::GuildTheme const theme = CoaPermanent::ThemeOf(bot->GetGuildId());
    if (theme.races.empty())
        return text;
    std::vector<uint8> const murlocRaces = CoaPermanentRules::ParseRaces(
        sConfigMgr->GetOption<std::string>("AiPlayerbot.CoaGuildTalk.MurlocRaces", "30,31", false));
    if (!IsMurlocGuild(theme.races, murlocRaces))
        return text;

    return WithMurlocSound(text, chance, urand(0, 99), urand(0, 9999));
}
