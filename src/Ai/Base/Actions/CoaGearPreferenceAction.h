/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_COAGEARPREFERENCEACTION_H
#define PLAYERBOTS_COAGEARPREFERENCEACTION_H

#include "Action.h"

class PlayerbotAI;

// "gear": the bot says its armor and weapon preference. "gear armor <cloth|leather|mail|plate|any>" and
// "gear weapon <two-hand sword|dagger|staff|...|any>" set it, "gear clear" removes both (coa-home-server#115).
class CoaGearPreferenceAction : public Action
{
public:
    CoaGearPreferenceAction(PlayerbotAI* botAI) : Action(botAI, "gear") {}

    bool Execute(Event event) override;
};

#endif
