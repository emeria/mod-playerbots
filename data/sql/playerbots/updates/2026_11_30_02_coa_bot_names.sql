-- CoA home (emeria/coa-home-server#187): a full name set for a single random bot, such as a themed guild's
-- member. At startup the bot is given this name in place of the one AiPlayerbot.CoaBotSurname would give it.
-- A name that is taken, or that the realm refuses, is not given: the bot keeps the one it has.
-- guid is characters.guid. Delete the row and the bot follows AiPlayerbot.CoaBotSurname again at the next start.
CREATE TABLE IF NOT EXISTS `playerbots_bot_names` (
    `guid` INT UNSIGNED NOT NULL,
    `name` VARCHAR(48) NOT NULL,
    PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
