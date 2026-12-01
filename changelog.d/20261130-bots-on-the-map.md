---
area: bots
type: added
audience: players
title: Your bots on the world map
---
A map addon can now ask where your bots are: the bots in your group and your alts logged in as bots, with name, level, class and what they are doing (fighting, in a dungeon, on a flight, resting...). It can also ask how many random bots are in each zone. OpenMap draws both.

- The server sends nothing unless the map asks, at most once every 2 seconds per player. The zone counts are counted once every 30 seconds for the whole server.

For hosts: `AiPlayerbot.CoaBotMap.Addon` and `AiPlayerbot.CoaBotMap.ZoneCounts` in `playerbots.conf`, both on by default. No SQL.
