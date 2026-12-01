-- CoA home (emeria/coa-home-server#255): the classes a themed guild is filled with.
-- classes: class ids with commas between them ("1,8"); empty: every class. ".playerbots theme fill" picks only
-- these classes, and a guild open to random bots takes only these classes. Set by ".playerbots theme create" and
-- ".playerbots theme classes".
ALTER TABLE `playerbots_themed_guilds`
    ADD COLUMN `classes` VARCHAR(64) NOT NULL DEFAULT '' AFTER `max_members`;
