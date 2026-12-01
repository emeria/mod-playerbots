/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#ifndef PLAYERBOTS_COA_GEAR_PREFERENCE_RULE_H
#define PLAYERBOTS_COA_GEAR_PREFERENCE_RULE_H

// A bot's armor and weapon preference, set by its player (emeria/coa-home-server#115), with no game types for the
// unit test. The numbers are the WotLK item classes, subclasses and inventory types of ItemTemplate.h.
//
// A preference does not forbid anything: an item that does not fit scores MissFactor times its worth, so it is only
// taken when nothing that fits is there (an empty slot). A weapon that fits scores WeaponFitFactor times its worth,
// which outweighs the spec's own shape penalty (0.1 on a two-hander for a one-hand spec): the player's word wins.
// A bot with no preference scores every item as before (factor 1).
#include <string>

namespace CoaGearPreferenceRule
{
    inline constexpr int NoPref = -1;     // no preference
    inline constexpr int NotAType = -2;  // a word that names no armor or weapon type

    inline constexpr float MissFactor = 0.05f;
    inline constexpr float WeaponFitFactor = 3.0f;

    inline constexpr unsigned ITEM_CLASS_WEAPON = 2;
    inline constexpr unsigned ITEM_CLASS_ARMOR = 4;

    inline constexpr int ARMOR_CLOTH = 1;
    inline constexpr int ARMOR_LEATHER = 2;
    inline constexpr int ARMOR_MAIL = 3;
    inline constexpr int ARMOR_PLATE = 4;
    inline constexpr int ARMOR_SHIELD = 6;

    inline constexpr int WEAPON_AXE = 0;
    inline constexpr int WEAPON_AXE2 = 1;
    inline constexpr int WEAPON_BOW = 2;
    inline constexpr int WEAPON_GUN = 3;
    inline constexpr int WEAPON_MACE = 4;
    inline constexpr int WEAPON_MACE2 = 5;
    inline constexpr int WEAPON_POLEARM = 6;
    inline constexpr int WEAPON_SWORD = 7;
    inline constexpr int WEAPON_SWORD2 = 8;
    inline constexpr int WEAPON_STAFF = 10;
    inline constexpr int WEAPON_FIST = 13;
    inline constexpr int WEAPON_DAGGER = 15;
    inline constexpr int WEAPON_THROWN = 16;
    inline constexpr int WEAPON_CROSSBOW = 18;
    inline constexpr int WEAPON_WAND = 19;

    inline constexpr unsigned INVTYPE_CLOAK = 16;
    inline constexpr unsigned INVTYPE_HOLDABLE = 23;

    struct Pref
    {
        int armor = NoPref;
        int weapon = NoPref;

        bool Empty() const { return armor == NoPref && weapon == NoPref; }
    };

    inline std::string Lower(std::string text)
    {
        for (char& c : text)
            if (c >= 'A' && c <= 'Z')
                c = char(c - 'A' + 'a');
        return text;
    }

    // "none", "any" and "clear" remove the preference.
    inline bool IsClearWord(std::string const& word)
    {
        std::string const w = Lower(word);
        return w == "none" || w == "any" || w == "clear" || w == "off";
    }

    inline int ParseArmor(std::string const& word)
    {
        std::string const w = Lower(word);
        if (IsClearWord(w))
            return NoPref;
        if (w == "cloth")
            return ARMOR_CLOTH;
        if (w == "leather")
            return ARMOR_LEATHER;
        if (w == "mail")
            return ARMOR_MAIL;
        if (w == "plate")
            return ARMOR_PLATE;
        return NotAType;
    }

    // The rest of the chat line after "weapon": "two-hand sword", "2h sword", "sword", "staff", "bow".
    inline int ParseWeapon(std::string const& text)
    {
        std::string w = Lower(text);
        if (IsClearWord(w))
            return NoPref;

        bool twoHand = false;
        for (char const* prefix : {"two-handed ", "two-hand ", "two handed ", "two hand ", "2h ", "2-hand "})
        {
            std::string const p(prefix);
            if (w.rfind(p, 0) == 0)
            {
                twoHand = true;
                w = w.substr(p.size());
                break;
            }
        }
        if (!twoHand)
        {
            for (char const* prefix : {"one-handed ", "one-hand ", "one handed ", "one hand ", "1h ", "1-hand "})
            {
                std::string const p(prefix);
                if (w.rfind(p, 0) == 0)
                {
                    w = w.substr(p.size());
                    break;
                }
            }
        }
        if (w.size() > 1 && w.back() == 's' && w != "fists")
            w.pop_back();  // "daggers", "swords"

        if (w == "sword")
            return twoHand ? WEAPON_SWORD2 : WEAPON_SWORD;
        if (w == "axe")
            return twoHand ? WEAPON_AXE2 : WEAPON_AXE;
        if (w == "mace")
            return twoHand ? WEAPON_MACE2 : WEAPON_MACE;
        if (twoHand)
        {
            if (w == "staff" || w == "stave")
                return WEAPON_STAFF;
            if (w == "polearm")
                return WEAPON_POLEARM;
            return NotAType;
        }
        if (w == "staff" || w == "stave")
            return WEAPON_STAFF;
        if (w == "polearm")
            return WEAPON_POLEARM;
        if (w == "dagger")
            return WEAPON_DAGGER;
        if (w == "fist" || w == "fists" || w == "fist weapon")
            return WEAPON_FIST;
        if (w == "bow")
            return WEAPON_BOW;
        if (w == "gun")
            return WEAPON_GUN;
        if (w == "crossbow")
            return WEAPON_CROSSBOW;
        if (w == "wand")
            return WEAPON_WAND;
        if (w == "thrown")
            return WEAPON_THROWN;
        return NotAType;
    }

    inline char const* ArmorName(int armor)
    {
        switch (armor)
        {
            case ARMOR_CLOTH: return "cloth";
            case ARMOR_LEATHER: return "leather";
            case ARMOR_MAIL: return "mail";
            case ARMOR_PLATE: return "plate";
            default: return "any";
        }
    }

    inline char const* WeaponName(int weapon)
    {
        switch (weapon)
        {
            case WEAPON_AXE: return "one-hand axe";
            case WEAPON_AXE2: return "two-hand axe";
            case WEAPON_BOW: return "bow";
            case WEAPON_GUN: return "gun";
            case WEAPON_MACE: return "one-hand mace";
            case WEAPON_MACE2: return "two-hand mace";
            case WEAPON_POLEARM: return "polearm";
            case WEAPON_SWORD: return "one-hand sword";
            case WEAPON_SWORD2: return "two-hand sword";
            case WEAPON_STAFF: return "staff";
            case WEAPON_FIST: return "fist weapon";
            case WEAPON_DAGGER: return "dagger";
            case WEAPON_THROWN: return "thrown";
            case WEAPON_CROSSBOW: return "crossbow";
            case WEAPON_WAND: return "wand";
            default: return "any";
        }
    }

    // A bow, gun, crossbow, wand or thrown weapon: it goes in the ranged slot.
    inline bool IsRangedWeapon(int subClass)
    {
        return subClass == WEAPON_BOW || subClass == WEAPON_GUN || subClass == WEAPON_CROSSBOW ||
               subClass == WEAPON_WAND || subClass == WEAPON_THROWN;
    }

    inline bool IsTwoHandWeapon(int subClass)
    {
        return subClass == WEAPON_AXE2 || subClass == WEAPON_MACE2 || subClass == WEAPON_SWORD2 ||
               subClass == WEAPON_STAFF || subClass == WEAPON_POLEARM;
    }

    // Whether the item is one the preference is about and fits it. An item the preference says nothing about
    // (a ring, a cloak, a bow for a bot told "two-hand sword") always fits.
    inline bool Fits(Pref const& pref, unsigned itemClass, int subClass, unsigned inventoryType)
    {
        if (itemClass == ITEM_CLASS_ARMOR)
        {
            // Body armor: a cloak is cloth for every class, so it is left out.
            if (pref.armor != NoPref && subClass >= ARMOR_CLOTH && subClass <= ARMOR_PLATE &&
                inventoryType != INVTYPE_CLOAK)
                return subClass == pref.armor;

            // A two-hander leaves no hand for a shield or an off-hand item.
            if (pref.weapon != NoPref && !IsRangedWeapon(pref.weapon) && IsTwoHandWeapon(pref.weapon) &&
                (subClass == ARMOR_SHIELD || inventoryType == INVTYPE_HOLDABLE))
                return false;
            return true;
        }

        if (itemClass == ITEM_CLASS_WEAPON && pref.weapon != NoPref)
        {
            // A melee preference says nothing about the ranged slot, and a ranged one nothing about melee.
            if (IsRangedWeapon(subClass) != IsRangedWeapon(pref.weapon))
                return true;
            return subClass == pref.weapon;
        }

        return true;
    }

    // The factor on the item's score.
    inline float Factor(Pref const& pref, unsigned itemClass, int subClass, unsigned inventoryType)
    {
        if (pref.Empty())
            return 1.0f;
        if (!Fits(pref, itemClass, subClass, inventoryType))
            return MissFactor;
        if (itemClass == ITEM_CLASS_WEAPON && subClass == pref.weapon)
            return WeaponFitFactor;
        return 1.0f;
    }
}

#endif
