---
area: bots
type: added
audience: players
title: Tell a bot which armor and weapon to keep to
---
Whisper a bot `gear armor plate` or `gear weapon two-hand sword`, and it keeps to that type when it gears up at a new level, equips from its bags, loots and rolls Need. `gear` says what it keeps to now, `gear armor any` or `gear weapon any` drops one, and `gear clear` drops both. The preference is kept per character.

- An item of another type is still worn when nothing of the asked type is there for the slot.
- A two-hand weapon leaves no room for a shield or an off-hand item.
- A bot refuses a type it can't wear or use.
- A bot without a preference gears as before.

For hosts: needs the SQL update `playerbots/updates/2026_11_30_04_coa_gear_preference.sql`. Without it the bot says gear preferences are off.
