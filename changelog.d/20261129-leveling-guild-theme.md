---
area: bots
type: added
audience: hosts
title: Leveling guild theme
---
A guild with the theme `leveling` is for characters of its level range (`min level` to `max level` of `.playerbots theme set`; under 30 when no max level is given).

- Its officers invite only players of that range, and answer such a player who asks for a guild before any other guild does. Their call in General says who the guild is for.
- An officer in the zone of a player of the range who has no guild whispers an offer; on "yes" the invitation follows.
- A member within 60 yards of a player of the range who plays alone whispers an offer to group; on "yes" it joins the player's party at its own level.
- A random-bot member above the range says goodbye in guild chat and leaves. Real players, permanent bots and the leader stay. With `open 1`, lower random bots take the free places.

Settings: `AiPlayerbot.Permanent.Leveling.Enable`, `.GroupOffer`, `.Recruit`, `.Leave`, `.RestHours`.
