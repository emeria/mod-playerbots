---
area: bots
type: added
audience: hosts
title: New bots take the role their level bracket is short of
---
With `AiPlayerbot.CoaSpecBalance.Enable = 1`, a random bot of a Conquest of Azeroth class that reaches level 10 takes the role the online bots of its level bracket are most short of: tank, healer or damage, against `TankTargetPct` and `HealerTargetPct` (20 and 20 by default). Its role is saved, so it never changes at a later login, and bots that already have their role keep it. Off by default: bots then pick their role from their guid as before.
