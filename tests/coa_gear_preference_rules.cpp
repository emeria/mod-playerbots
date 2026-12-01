#include "CoaGearPreferenceRule.h"

#include <cassert>

using namespace CoaGearPreferenceRule;

int main()
{
    // Words from chat.
    assert(ParseArmor("plate") == ARMOR_PLATE);
    assert(ParseArmor("Leather") == ARMOR_LEATHER);
    assert(ParseArmor("any") == NoPref && ParseArmor("none") == NoPref);
    assert(ParseArmor("silk") == NotAType);

    assert(ParseWeapon("two-hand sword") == WEAPON_SWORD2);
    assert(ParseWeapon("2h sword") == WEAPON_SWORD2);
    assert(ParseWeapon("Two-Handed Axe") == WEAPON_AXE2);
    assert(ParseWeapon("sword") == WEAPON_SWORD);
    assert(ParseWeapon("one-hand mace") == WEAPON_MACE);
    assert(ParseWeapon("daggers") == WEAPON_DAGGER);
    assert(ParseWeapon("staff") == WEAPON_STAFF);
    assert(ParseWeapon("two-hand staff") == WEAPON_STAFF);
    assert(ParseWeapon("bow") == WEAPON_BOW);
    assert(ParseWeapon("fist weapon") == WEAPON_FIST);
    assert(ParseWeapon("any") == NoPref);
    assert(ParseWeapon("two-hand dagger") == NotAType);
    assert(ParseWeapon("banana") == NotAType);

    assert(std::string(WeaponName(WEAPON_SWORD2)) == "two-hand sword");
    assert(std::string(ArmorName(ARMOR_PLATE)) == "plate");
    assert(std::string(ArmorName(NoPref)) == "any");

    unsigned const chest = 5, cloak = INVTYPE_CLOAK, mainHand = 13, twoHand = 17, shield = 14, ranged = 15;

    // No preference: every item scores as before.
    Pref none;
    assert(none.Empty());
    assert(Factor(none, ITEM_CLASS_ARMOR, ARMOR_CLOTH, chest) == 1.0f);
    assert(Factor(none, ITEM_CLASS_WEAPON, WEAPON_DAGGER, mainHand) == 1.0f);

    // "armor plate" and "weapon two-hand sword" (the issue's done-when).
    Pref pref;
    pref.armor = ARMOR_PLATE;
    pref.weapon = WEAPON_SWORD2;
    assert(Fits(pref, ITEM_CLASS_ARMOR, ARMOR_PLATE, chest));
    assert(!Fits(pref, ITEM_CLASS_ARMOR, ARMOR_LEATHER, chest));
    assert(Factor(pref, ITEM_CLASS_ARMOR, ARMOR_LEATHER, chest) == MissFactor);
    assert(Factor(pref, ITEM_CLASS_ARMOR, ARMOR_PLATE, chest) == 1.0f);
    assert(Fits(pref, ITEM_CLASS_ARMOR, ARMOR_CLOTH, cloak));         // a cloak is not body armor
    assert(Factor(pref, ITEM_CLASS_WEAPON, WEAPON_SWORD2, twoHand) == WeaponFitFactor);
    assert(Factor(pref, ITEM_CLASS_WEAPON, WEAPON_AXE2, twoHand) == MissFactor);
    assert(Factor(pref, ITEM_CLASS_WEAPON, WEAPON_DAGGER, mainHand) == MissFactor);
    assert(!Fits(pref, ITEM_CLASS_ARMOR, ARMOR_SHIELD, shield));      // no hand left for a shield
    assert(!Fits(pref, ITEM_CLASS_ARMOR, 0, INVTYPE_HOLDABLE));       // nor an off-hand item
    assert(Fits(pref, ITEM_CLASS_WEAPON, WEAPON_BOW, ranged));        // the ranged slot is not its business

    // A one-hand preference keeps the shield.
    Pref oneHand;
    oneHand.weapon = WEAPON_SWORD;
    assert(Fits(oneHand, ITEM_CLASS_ARMOR, ARMOR_SHIELD, shield));
    assert(!Fits(oneHand, ITEM_CLASS_WEAPON, WEAPON_SWORD2, twoHand));
    assert(Fits(oneHand, ITEM_CLASS_ARMOR, ARMOR_MAIL, chest));       // no armor preference

    // A ranged preference leaves melee alone.
    Pref bow;
    bow.weapon = WEAPON_BOW;
    assert(Fits(bow, ITEM_CLASS_WEAPON, WEAPON_DAGGER, mainHand));
    assert(!Fits(bow, ITEM_CLASS_WEAPON, WEAPON_GUN, ranged));
    assert(Factor(bow, ITEM_CLASS_WEAPON, WEAPON_BOW, ranged) == WeaponFitFactor);
    assert(Fits(bow, ITEM_CLASS_ARMOR, ARMOR_SHIELD, shield));
    return 0;
}
