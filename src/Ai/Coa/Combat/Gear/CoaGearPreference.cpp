/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "CoaGearPreference.h"

#include "CoaEconomyDb.h"
#include "DatabaseEnv.h"
#include "ItemTemplate.h"
#include "Player.h"
#include "Playerbots.h"

#include <mutex>
#include <unordered_map>

namespace
{
constexpr char const* TableName = "playerbots_coa_gear_preference";

std::mutex lock;
bool loaded = false;
bool tableReady = false;
std::unordered_map<uint32, CoaGearPreferenceRule::Pref> prefs;

// The table is small (one row per bot a player gave a preference), so it is read once, on first use. Call with the
// lock held.
void LoadOnce()
{
    if (loaded)
        return;
    loaded = true;

    tableReady = CoaEconomy::Db::HasTable(TableName, {"guid", "armor", "weapon"});
    if (!tableReady)
        return;

    if (QueryResult result = PlayerbotsDatabase.Query("SELECT guid, armor, weapon FROM {}", TableName))
    {
        do
        {
            Field* fields = result->Fetch();
            CoaGearPreferenceRule::Pref pref;
            pref.armor = fields[1].Get<int8>();
            pref.weapon = fields[2].Get<int8>();
            if (!pref.Empty())
                prefs[fields[0].Get<uint32>()] = pref;
        } while (result->NextRow());
    }
}
}

namespace CoaGearPreference
{
CoaGearPreferenceRule::Pref Get(Player const* player)
{
    if (!player)
        return {};

    std::lock_guard<std::mutex> guard(lock);
    LoadOnce();
    auto it = prefs.find(player->GetGUID().GetCounter());
    return it == prefs.end() ? CoaGearPreferenceRule::Pref{} : it->second;
}

bool Set(Player const* player, CoaGearPreferenceRule::Pref const& pref)
{
    if (!player)
        return false;

    uint32 const guid = player->GetGUID().GetCounter();
    std::lock_guard<std::mutex> guard(lock);
    LoadOnce();
    if (!tableReady)
        return false;

    if (pref.Empty())
    {
        prefs.erase(guid);
        PlayerbotsDatabase.Execute("DELETE FROM {} WHERE guid = {}", TableName, guid);
    }
    else
    {
        prefs[guid] = pref;
        PlayerbotsDatabase.Execute("REPLACE INTO {} (guid, armor, weapon) VALUES ({}, {}, {})", TableName, guid,
                                   pref.armor, pref.weapon);
    }
    return true;
}

float Factor(Player const* player, ItemTemplate const* proto)
{
    if (!proto)
        return 1.0f;
    return CoaGearPreferenceRule::Factor(Get(player), proto->Class, int(proto->SubClass), proto->InventoryType);
}

bool Fits(Player const* player, ItemTemplate const* proto)
{
    if (!proto)
        return true;
    return CoaGearPreferenceRule::Fits(Get(player), proto->Class, int(proto->SubClass), proto->InventoryType);
}
}
