---
area: bots
type: added
audience: hosts
title: Race list and size for themed guilds
---
A themed guild can be limited to some races and have a size of its own (the two Murloc tribes use both).

- `.playerbots theme races "<guild>" <30,31|none>` sets the races the guild takes. With a list, an open guild takes any random bot of those races inside its level range, and no other bot.
- `.playerbots theme size "<guild>" <members>` sets how many members the guild is filled to with random bots (0: no size of its own).
- A bot officer invites only players of those races, and a bot of another race declines an invitation to the guild.
- `.playerbots theme set` keeps a guild's races and size, and `.playerbots theme list` shows them.

A player who invites a character of another race by hand is not stopped: the core has no hook before a guild invitation.

Needs the SQL update `2026_11_30_01_coa_themed_guild_races.sql` (two columns in `playerbots_themed_guilds`). Without it the themed guilds are read as before, with no race list and no size.
