-- CoA home (emeria/coa-home-server#194): the bot guild a player's character joined through Deckard Cain.
-- Written by CoaCain.cpp on a join, deleted when the character goes back to the players' guild through him.
-- Read by guild\Join-HomeGuild.ps1 of coa-home-server: a character in the guild it chose is not moved to the
-- players' guild.
CREATE TABLE IF NOT EXISTS `playerbots_guild_choices` (
    `guid` INT UNSIGNED NOT NULL,
    `guildid` INT UNSIGNED NOT NULL,
    `chosen_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
