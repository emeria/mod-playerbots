-- CoA home (emeria/coa-home-server#260): game events set for a later time by ".coaworld event schedule".
-- events: game_event ids with commas between them, started in this order ("14,62,15,90"). start_time: unix time.
-- length_minutes: 0 starts the events and leaves them to run; more stops them that many minutes after the start.
CREATE TABLE IF NOT EXISTS `playerbots_coa_event_schedule` (
    `id` INT UNSIGNED NOT NULL,
    `events` VARCHAR(64) NOT NULL,
    `label` VARCHAR(100) NOT NULL DEFAULT '',
    `start_time` BIGINT NOT NULL,
    `length_minutes` INT UNSIGNED NOT NULL DEFAULT 0,
    PRIMARY KEY (`id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
