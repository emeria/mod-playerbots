-- CoA home (emeria/coa-home-server#258): the war chests of the contested chest event (CoaWorldChest.cpp).
-- Copies of the Gurubashi Arena's chest (179697: lock 1599, opened with the 8 s "Opening" cast that a hit stops),
-- one per band of levels, each with its own loot: one or two rare world drops of those levels, taken from the
-- world's rare drop tables (reference_loot_template 24017 to 24069, two levels each).
--   994258: the spots of levels 20 to 32 (Southshore and Tarren Mill, Astranaar and Splintertree Post)
--   994259: levels 30 to 45 (Refuge Pointe and Hammerfall, the Rebel Camp and Grom'gol)
--   994260: levels 35 to 60 (the Gurubashi Arena)
-- Each chest's rare items are reference_loot_template 1994258 to 1994260 (the chest's entry plus 1000000). They
-- must not share an entry with any gameobject_loot_template row: the core looks a reference up in the chest's own
-- table when it scans for quest loot at startup (LootTemplate::HasQuestDrop), so a chest whose reference has its
-- own entry calls itself until the stack runs out (emeria/coa-home-server#288).
-- To change what a chest gives, change its reference_loot_template rows (1994258 to 1994260).

DELETE FROM `gameobject_template_addon` WHERE `entry` IN (994258, 994259, 994260);
DELETE FROM `gameobject_template` WHERE `entry` IN (994258, 994259, 994260);
DELETE FROM `gameobject_loot_template` WHERE `Entry` IN (994258, 994259, 994260);
DELETE FROM `reference_loot_template` WHERE `Entry` IN (994258, 994259, 994260, 1994258, 1994259, 1994260);

INSERT INTO `gameobject_template` (`entry`, `type`, `displayId`, `name`, `IconName`, `castBarCaption`, `unk1`, `size`,
    `Data0`, `Data1`, `Data2`, `Data3`, `AIName`, `ScriptName`) VALUES
(994258, 3, 259, 'War Chest', '', '', '', 1.5, 1599, 994258, 0, 1, '', ''),
(994259, 3, 259, 'War Chest', '', '', '', 1.5, 1599, 994259, 0, 1, '', ''),
(994260, 3, 259, 'War Chest', '', '', '', 1.5, 1599, 994260, 0, 1, '', '');

INSERT INTO `gameobject_template_addon` (`entry`, `faction`, `flags`) VALUES
(994258, 94, 0),
(994259, 94, 0),
(994260, 94, 0);

-- Each chest rolls its reference twice: one rare for sure, a second one half the time. (On a reference row, Item is
-- only a key; the core rolls the reference MaxCount times.)
INSERT INTO `gameobject_loot_template` (`Entry`, `Item`, `Reference`, `Chance`, `QuestRequired`, `LootMode`, `GroupId`,
    `MinCount`, `MaxCount`, `Comment`) VALUES
(994258, 1, 1994258, 100, 0, 1, 0, 1, 1, 'War Chest 20-32: a rare world drop'),
(994258, 2, 1994258, 50, 0, 1, 0, 1, 1, 'War Chest 20-32: a second one, half the time'),
(994259, 1, 1994259, 100, 0, 1, 0, 1, 1, 'War Chest 30-45: a rare world drop'),
(994259, 2, 1994259, 50, 0, 1, 0, 1, 1, 'War Chest 30-45: a second one, half the time'),
(994260, 1, 1994260, 100, 0, 1, 0, 1, 1, 'War Chest 35-60: a rare world drop'),
(994260, 2, 1994260, 50, 0, 1, 0, 1, 1, 'War Chest 35-60: a second one, half the time');

-- One group per chest: each roll gives one of these items, all equally likely.
INSERT INTO `reference_loot_template` (`Entry`, `Item`, `Reference`, `Chance`, `QuestRequired`, `LootMode`, `GroupId`,
    `MinCount`, `MaxCount`, `Comment`)
SELECT 1994258, `Item`, 0, 0, 0, 1, 1, 1, 1, 'War Chest 20-32' FROM `reference_loot_template`
WHERE `Entry` IN (24065, 24067, 24069, 24049, 24051, 24053, 24055) AND `Reference` = 0 GROUP BY `Item`;

INSERT INTO `reference_loot_template` (`Entry`, `Item`, `Reference`, `Chance`, `QuestRequired`, `LootMode`, `GroupId`,
    `MinCount`, `MaxCount`, `Comment`)
SELECT 1994259, `Item`, 0, 0, 0, 1, 1, 1, 1, 'War Chest 30-45' FROM `reference_loot_template`
WHERE `Entry` IN (24053, 24055, 24057, 24038, 24040, 24042, 24044, 24046) AND `Reference` = 0 GROUP BY `Item`;

INSERT INTO `reference_loot_template` (`Entry`, `Item`, `Reference`, `Chance`, `QuestRequired`, `LootMode`, `GroupId`,
    `MinCount`, `MaxCount`, `Comment`)
SELECT 1994260, `Item`, 0, 0, 0, 1, 1, 1, 1, 'War Chest 35-60' FROM `reference_loot_template`
WHERE `Entry` IN (24038, 24040, 24042, 24044, 24046, 24026, 24028, 24030, 24032, 24034, 24017, 24019, 24021)
    AND `Reference` = 0 GROUP BY `Item`;
