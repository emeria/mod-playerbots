-- CoA home (emeria/coa-home-server#194): Deckard Cain, beside each city's guild master. His menu is the script
-- npc_coa_deckard_cain (src/Ai/Coa/World/CoaCain.cpp). Entry and text id 994194 are CoaCainRules::NPC_ENTRY and
-- NPC_TEXT. Friendly to both sides (faction 35): the script lists only the guilds of the player's side.
-- The look is a stand-in from the client: Khadgar's model (an old man in a robe) with his staff. The Heroes of the
-- Storm model is a later trial (emeria/coa-home-server#195).
-- Can be run again: every row is deleted before it is added.

DELETE FROM `creature` WHERE `id` = 994194;
DELETE FROM `creature_equip_template` WHERE `CreatureID` = 994194;
DELETE FROM `creature_template_model` WHERE `CreatureID` = 994194;
DELETE FROM `creature_template` WHERE `entry` = 994194;
DELETE FROM `npc_text` WHERE `ID` = 994194;

INSERT INTO `creature_template` (`entry`, `name`, `subname`, `minlevel`, `maxlevel`, `faction`, `npcflag`, `unit_class`, `unit_flags`, `unit_flags2`, `type`, `flags_extra`, `ScriptName`) VALUES
(994194, 'Deckard Cain', 'Guild Recruiter', 60, 60, 35, 1, 1, 768, 2048, 7, 2, 'npc_coa_deckard_cain');

INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`) VALUES
(994194, 0, 18921, 1, 1);

INSERT INTO `creature_equip_template` (`CreatureID`, `ID`, `ItemID1`, `ItemID2`, `ItemID3`) VALUES
(994194, 1, 18873, 0, 0);

INSERT INTO `npc_text` (`ID`, `text0_0`, `text0_1`, `Probability0`) VALUES
(994194, 'Stay a while and listen.$B$BI keep the rolls of the guilds of this land. Name one and I will write you into it, or back into the guild you came from.', 'Stay a while and listen.$B$BI keep the rolls of the guilds of this land. Name one and I will write you into it, or back into the guild you came from.', 1);

-- One spawn per guild master, 2.5 yards to the side of them, facing the same way.
INSERT INTO `creature` (`guid`, `id`, `map`, `spawnMask`, `phaseMask`, `equipment_id`, `position_x`, `position_y`, `position_z`, `orientation`, `spawntimesecs`, `wander_distance`, `MovementType`, `Comment`) VALUES
(9941940, 994194, 0, 1, 1, 1, -8886.19, 616.71, 95.36, 3.526, 300, 0, 0, 'Deckard Cain: Stormwind, by Aldwin Laughlin'),
(9941941, 994194, 0, 1, 1, 1, -5015.33, -995.09, 503.97, 2.793, 300, 0, 0, 'Deckard Cain: Ironforge, by Jondor Steelbrow'),
(9941942, 994194, 1, 1, 1, 1, 10078.32, 2200.39, 1346.7, 1.833, 300, 0, 0, 'Deckard Cain: Darnassus, by Lysheana'),
(9941943, 994194, 530, 1, 1, 1, -4094.64, -11625.43, -138.66, 4.224, 300, 0, 0, 'Deckard Cain: the Exodar, by Funaam'),
(9941944, 994194, 1, 1, 1, 1, 1573.44, -4291.86, 26.28, 4.381, 300, 0, 0, 'Deckard Cain: Orgrimmar, by Urtrun Clanbringer'),
(9941945, 994194, 1, 1, 1, 1, -1292.37, 124.77, 131.7, 6.056, 300, 0, 0, 'Deckard Cain: Thunder Bluff, by Krumn'),
(9941946, 994194, 0, 1, 1, 1, 1588.78, 204.11, -55.26, 1.728, 300, 0, 0, 'Deckard Cain: Undercity, by Christopher Drakul'),
(9941947, 994194, 530, 1, 1, 1, 9474.5, -7342.94, 16.18, 3.142, 300, 0, 0, 'Deckard Cain: Silvermoon, by Tandrine'),
(9941948, 994194, 571, 1, 1, 1, 5769.09, 624.97, 650.17, 3.613, 300, 0, 0, 'Deckard Cain: Dalaran, by Andrew Matthews');
