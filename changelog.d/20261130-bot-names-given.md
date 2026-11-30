---
area: bots
type: added
audience: admins
title: A full name for a single random bot
---
A row in the new table `playerbots_bot_names` (guid, name) gives one random bot a full name of your choice, such as "Kegarink Flaskborne" for a raid guild's member. It is applied at the next start and wins over `AiPlayerbot.CoaBotSurname` in every mode. A name that is taken, or that the realm refuses, is not given. Delete the row and the bot follows the surname setting again.
