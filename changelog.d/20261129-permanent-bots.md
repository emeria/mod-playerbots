---
area: bots
type: added
audience: hosts
title: Permanent bots and themed guilds
---
A random bot can be marked permanent: `.playerbots permanent add <name> [leader|officer|member]`. It keeps its level, gear and guild. The periodic re-roll, `rndbot init`, `refresh`, `levelup`, `clear` and `teleport`, the level brackets, the level cap, `rndbot reset` and `DeleteRandomBotAccounts` leave it alone. To run one of those commands on a permanent bot, name it with `force`: `rndbot init force <name>`. Leaders and officers stay online while a real player is.

A guild can be given a theme: `.playerbots theme set "<guild>" <raid|leveling|merchant|pvp> [open 0|1] [min level] [max level]`. Random bots aren't put in a themed guild unless it is open and they fit it, its members don't leave on their own, `DeleteRandomBotGuilds` keeps it, and it doesn't count toward `RandomBotGuildCount`. Both commands work from the console. The setting is `AiPlayerbot.Permanent.Enable`.
