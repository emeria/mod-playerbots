-- CoA home (emeria/coa-home-server#184): a themed guild can be limited to some races and have a size of its own.
-- races: race ids with commas between them ("30" or "30,31"); empty: every race. The two Murloc tribes use it.
-- max_members: random bots are put in the guild only below this many members; 0: no size of its own.
-- Set with ".playerbots theme races" and ".playerbots theme size".
ALTER TABLE `playerbots_themed_guilds`
    ADD COLUMN `races` VARCHAR(64) NOT NULL DEFAULT '' AFTER `max_level`,
    ADD COLUMN `max_members` SMALLINT UNSIGNED NOT NULL DEFAULT 0 AFTER `races`;
