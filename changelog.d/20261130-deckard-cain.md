---
area: bots
type: added
audience: players
title: Deckard Cain puts you in a bot guild
---
An NPC named Deckard Cain stands beside the guild master of each city (Stormwind, Ironforge, Darnassus, the Exodar, Orgrimmar, Thunder Bluff, Undercity, Silvermoon and Dalaran). Talk to him to join a bot guild of your side, or to go back to the players' guild.

- The themed guilds are listed first, each with what it is. "Show me the other bot guilds" lists the rest.
- If you are in a guild, he asks before you leave it. A guild's leader has to hand the guild over or disband it first.
- A guild with a race list (the two Murloc tribes) is shown only to those races, and a leveling guild only to characters in its level range. Both are checked again when you pick.
- A tribe's size of 30 is for its bots: a player always gets in.

For hosts: `AiPlayerbot.CoaCain.Enable` and `AiPlayerbot.CoaCain.HomeGuild` in `playerbots.conf`. Needs the SQL updates `world/updates/2026_11_30_00_coa_deckard_cain.sql` (the NPC and his nine spawns) and `playerbots/updates/2026_11_30_03_coa_guild_choices.sql` (the table that records a join).
