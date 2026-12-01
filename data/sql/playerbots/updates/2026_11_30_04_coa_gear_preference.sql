-- CoA home (emeria/coa-home-server#115): the armor and weapon type a player asked a bot to keep to ("gear armor plate",
-- "gear weapon two-hand sword"). Written and read by CoaGearPreference.cpp; a bot without a row gears as before.
-- armor and weapon are the WotLK item subclasses (armor 1 cloth to 4 plate, weapon 0-19), -1 for no preference.
CREATE TABLE IF NOT EXISTS `playerbots_coa_gear_preference` (
    `guid` INT UNSIGNED NOT NULL,
    `armor` TINYINT NOT NULL DEFAULT -1,
    `weapon` TINYINT NOT NULL DEFAULT -1,
    PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
