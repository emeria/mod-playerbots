-- CoA home (emeria/coa-home-server#107): random bots that are permanent, and guilds with a theme.
-- A permanent bot keeps its level, gear and guild: the re-rolls, the "rndbot" console commands, the level
-- brackets, the level cap and the account purge leave it alone. guid is characters.guid.
-- role: leader, officer or member. Leaders and officers stay online while a real player is.
CREATE TABLE IF NOT EXISTS `playerbots_permanent_bots` (
    `guid` INT UNSIGNED NOT NULL,
    `role` VARCHAR(16) NOT NULL DEFAULT 'member',
    `note` VARCHAR(255) NOT NULL DEFAULT '',
    PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- A themed guild is kept by DeleteRandomBotGuilds, isn't counted in RandomBotGuildCount, and its members don't
-- leave it on their own. guildid is guild.guildid. theme: raid, leveling, merchant or pvp.
-- open_to_random 1: random bots that fit the theme may be put in it. min_level and max_level bound who fits
-- (0: no bound). settings: JSON for the theme (raid times, and so on), written by the setup script.
CREATE TABLE IF NOT EXISTS `playerbots_themed_guilds` (
    `guildid` INT UNSIGNED NOT NULL,
    `theme` VARCHAR(16) NOT NULL,
    `open_to_random` TINYINT UNSIGNED NOT NULL DEFAULT 0,
    `min_level` TINYINT UNSIGNED NOT NULL DEFAULT 0,
    `max_level` TINYINT UNSIGNED NOT NULL DEFAULT 0,
    `settings` TEXT NULL,
    PRIMARY KEY (`guildid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
