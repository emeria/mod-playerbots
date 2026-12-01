/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "CoaGearPreferenceAction.h"

#include "CoaGearPreference.h"
#include "Event.h"
#include "Playerbots.h"

#include <sstream>

namespace
{
std::string Describe(CoaGearPreferenceRule::Pref const& pref)
{
    if (pref.Empty())
        return "Gear: no preference, I wear what scores best.";
    return std::string("Gear: armor ") + CoaGearPreferenceRule::ArmorName(pref.armor) + ", weapon " +
           CoaGearPreferenceRule::WeaponName(pref.weapon) + ".";
}

std::string Trim(std::string text)
{
    size_t const start = text.find_first_not_of(' ');
    if (start == std::string::npos)
        return {};
    size_t const end = text.find_last_not_of(' ');
    return text.substr(start, end - start + 1);
}
}

bool CoaGearPreferenceAction::Execute(Event event)
{
    using namespace CoaGearPreferenceRule;

    std::string const param = Trim(event.getParam());
    Pref pref = CoaGearPreference::Get(bot);

    if (param.empty())
    {
        botAI->TellMaster(Describe(pref));
        return true;
    }

    std::string word;
    std::istringstream in(param);
    in >> word;
    word = Lower(word);
    std::string const value = Trim(param.substr(word.size()));

    if (word == "clear" || word == "reset")
        pref = Pref{};
    else if (word == "armor" || word == "armour")
    {
        int const armor = ParseArmor(value);
        if (armor == NotAType)
        {
            botAI->TellMaster("Usage: gear armor <cloth|leather|mail|plate|any>");
            return true;
        }
        if (armor != NoPref && !(bot->GetArmorProficiency() & (1u << armor)))
        {
            botAI->TellMaster(std::string("I can't wear ") + ArmorName(armor) + ".");
            return true;
        }
        pref.armor = armor;
    }
    else if (word == "weapon")
    {
        int const weapon = ParseWeapon(value);
        if (weapon == NotAType)
        {
            botAI->TellMaster(
                "Usage: gear weapon <one-hand or two-hand sword, axe or mace|staff|polearm|dagger|fist|bow|gun|"
                "crossbow|wand|thrown|any>");
            return true;
        }
        if (weapon != NoPref && !(bot->GetWeaponProficiency() & (1u << weapon)))
        {
            botAI->TellMaster(std::string("I can't use a ") + WeaponName(weapon) + ".");
            return true;
        }
        pref.weapon = weapon;
    }
    else
    {
        botAI->TellMaster("Usage: gear, gear armor <type|any>, gear weapon <type|any>, gear clear");
        return true;
    }

    if (!CoaGearPreference::Set(bot, pref))
    {
        botAI->TellMaster("Gear preferences are off on this realm (the SQL update is missing).");
        return true;
    }

    botAI->TellMaster(Describe(pref));

    // What the bot already carries is weighed again at once; new gear and loot follow from now on.
    botAI->DoSpecificAction("equip upgrade", Event(), true);
    return true;
}
