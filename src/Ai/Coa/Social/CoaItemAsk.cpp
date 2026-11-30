/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "CoaItemAsk.h"

#include "AsyncCallbackProcessor.h"
#include "ChatHelper.h"
#include "CreatureData.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "GameObjectData.h"
#include "GameTime.h"
#include "ItemTemplate.h"
#include "Log.h"
#include "MapMgr.h"
#include "ObjectMgr.h"
#include "QueryCallback.h"
#include "QueryResult.h"
#include "QuestDef.h"
#include "ReputationMgr.h"
#include "SharedDefines.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

#include <cstdlib>
#include <set>
#include <unordered_map>

namespace CoaItemAsk
{
namespace
{
constexpr size_t ROWS_PER_TABLE = 80;  // the rows read of one loot table for one item
constexpr size_t SOURCES_KEPT = 6;     // the sources an answer can name
constexpr size_t CACHE_MAX = 512;

QueryCallbackProcessor queries;

struct Cached
{
    ItemFacts facts;
    uint64 atMs = 0;
};
std::unordered_map<uint32, Cached> cache;
std::unordered_map<uint32, std::vector<ItemDone>> waiting;

template <class Names>
std::string Localized(Names const& names, uint8 locale)
{
    char const* name = locale < TOTAL_LOCALES ? names[locale] : nullptr;
    if (!name || !*name)
        name = names[LOCALE_enUS];
    return name ? name : "";
}

// The zone of a place of the world: the dungeon's name inside an instance, else the zone the point is in.
std::string ZoneAt(uint32 mapId, float x, float y, float z, uint8 locale)
{
    MapEntry const* map = sMapStore.LookupEntry(mapId);
    if (!map)
        return "";
    if (map->Instanceable())
        return Localized(map->name, locale);
    uint32 const areaId = sMapMgr->GetAreaId(PHASEMASK_NORMAL, mapId, x, y, z);
    AreaTableEntry const* area = sAreaTableStore.LookupEntry(areaId);
    if (!area)
        return "";
    if (area->zone)
        if (AreaTableEntry const* zone = sAreaTableStore.LookupEntry(area->zone))
            area = zone;
    return Localized(area->area_name, locale);
}

std::string AreaName(uint32 areaId, uint8 locale)
{
    AreaTableEntry const* area = sAreaTableStore.LookupEntry(areaId);
    return area ? Localized(area->area_name, locale) : "";
}

// ---------------------------------------------------------------- the loot tables of an item

// The row kinds of the query, as its first column.
enum : uint32
{
    ROW_DROP = 0,
    ROW_OBJECT = 1,
    ROW_FISHING = 2,
    ROW_SKINNING = 3,
    ROW_PICKPOCKET = 4,
    ROW_VENDOR = 5,
};

// One query for every table an item can come from. Each row: kind, the entry of what gives it (a creature, an
// object, a fishing area), the item's own chance, its loot group, the rows of that group with no chance of their
// own, the sum of the group's chances, the chance of the reference it came through (100 for none), how many of the
// giver spawn, and one spawn's map and position. A reference is followed one level, which is how the drop tables
// are built. Every value is read back as text.
std::string LootQuery(uint32 itemId)
{
    std::string const id = std::to_string(itemId);
    std::string const limit = std::to_string(ROWS_PER_TABLE);

    // The two group columns of a loot row `row` of `table`.
    auto group = [](std::string const& table, std::string const& row)
    {
        return "(SELECT COUNT(*) FROM " + table + " g WHERE g.Entry=" + row + ".Entry AND g.GroupId=" + row +
               ".GroupId AND g.Chance=0 AND g.Reference=0),"
               "(SELECT COALESCE(SUM(ABS(g.Chance)),0) FROM " +
               table + " g WHERE g.Entry=" + row + ".Entry AND g.GroupId=" + row + ".GroupId)";
    };
    // The spawn columns of the giver `o`, and the join that finds one of its spawns.
    auto spawnColumns = [](std::string const& spawns)
    {
        return "(SELECT COUNT(*) FROM " + spawns + " n WHERE n.id=o.entry),s.map,s.position_x,s.position_y,s.position_z";
    };
    auto spawnJoin = [](std::string const& spawns)
    {
        return " LEFT JOIN " + spawns + " s ON s.guid=(SELECT MIN(x.guid) FROM " + spawns + " x WHERE x.id=o.entry)";
    };
    // The rows of `table` that hold the item itself.
    auto own = [&](std::string const& table)
    {
        return "(SELECT Entry,Chance,GroupId FROM " + table + " WHERE Item=" + id +
               " AND Reference=0 ORDER BY ABS(Chance) DESC LIMIT " + limit + ") l";
    };

    // A loot table owned by a template (`owner`, joined by `on`), with the spawns of that template.
    auto owned = [&](uint32 kind, std::string const& table, std::string const& owner, std::string const& on,
                     std::string const& spawns)
    {
        std::string const k = std::to_string(kind);
        std::string direct = "(SELECT " + k + ",o.entry,l.Chance,l.GroupId," + group(table, "l") + ",100," +
                             spawnColumns(spawns) + " FROM " + own(table) + " JOIN " + owner + " o ON " + on +
                             spawnJoin(spawns) + " LIMIT " + limit + ")";
        std::string referenced = "(SELECT " + k + ",o.entry,r.Chance,r.GroupId," +
                                 group("reference_loot_template", "r") + ",l.Chance," + spawnColumns(spawns) +
                                 " FROM (SELECT Entry,Chance,GroupId FROM reference_loot_template WHERE Item=" + id +
                                 " AND Reference=0 LIMIT 20) r JOIN " + table + " l ON l.Reference=r.Entry JOIN " +
                                 owner + " o ON " + on + spawnJoin(spawns) + " ORDER BY ABS(l.Chance) DESC LIMIT " +
                                 limit + ")";
        return direct + " UNION ALL " + referenced;
    };

    std::string sql = owned(ROW_DROP, "creature_loot_template", "creature_template", "o.lootid=l.Entry", "creature");
    sql += " UNION ALL " + owned(ROW_SKINNING, "skinning_loot_template", "creature_template", "o.skinloot=l.Entry",
                                 "creature");
    sql += " UNION ALL " + owned(ROW_PICKPOCKET, "pickpocketing_loot_template", "creature_template",
                                 "o.pickpocketloot=l.Entry", "creature");
    sql += " UNION ALL " + owned(ROW_OBJECT, "gameobject_loot_template", "gameobject_template",
                                 "o.Data1=l.Entry AND o.type IN (3,25)", "gameobject");
    sql += " UNION ALL (SELECT " + std::to_string(ROW_FISHING) + ",l.Entry,l.Chance,l.GroupId," +
           group("fishing_loot_template", "l") + ",100,0,NULL,NULL,NULL,NULL FROM " + own("fishing_loot_template") +
           ")";
    sql += " UNION ALL (SELECT " + std::to_string(ROW_VENDOR) + ",o.entry,0,0,0,0,100," + spawnColumns("creature") +
           " FROM (SELECT entry FROM npc_vendor WHERE item=" + id + " LIMIT 20) o" + spawnJoin("creature") + ")";
    return sql;
}

float Number(Field const& field) { return field.IsNull() ? 0.0f : std::strtof(field.Get<std::string>().c_str(), nullptr); }
uint32 Whole(Field const& field)
{
    return field.IsNull() ? 0 : uint32(std::strtoul(field.Get<std::string>().c_str(), nullptr, 10));
}

struct Spawn
{
    bool known = false;
    uint32 map = 0;
    float x = 0, y = 0, z = 0;
};

struct Found
{
    Source source;
    Spawn spawn;
    uint32 entry = 0;
};

// The rows of the query as sources, one per giver (its best chance kept), not yet named or placed.
std::vector<Found> ReadRows(QueryResult result)
{
    std::vector<Found> found;
    if (!result)
        return found;
    std::unordered_map<uint64, size_t> byGiver;
    do
    {
        Field* f = result->Fetch();
        uint32 const kind = Whole(f[0]);
        Found row;
        row.entry = Whole(f[1]);
        row.source.chance = Chance(Number(f[2]), Whole(f[3]), Whole(f[4]), Number(f[5]), Number(f[6]));
        row.source.spawns = Whole(f[7]);
        if (!f[8].IsNull())
            row.spawn = {true, Whole(f[8]), Number(f[9]), Number(f[10]), Number(f[11])};
        switch (kind)
        {
            case ROW_DROP: row.source.from = From::Drop; break;
            case ROW_OBJECT: row.source.from = From::Object; break;
            case ROW_FISHING: row.source.from = From::Fishing; break;
            case ROW_SKINNING: row.source.from = From::Skinning; break;
            case ROW_PICKPOCKET: row.source.from = From::Pickpocket; break;
            case ROW_VENDOR: row.source.from = From::Vendor; break;
            default: continue;
        }
        // A creature or an object nobody can meet gives nothing a player can go and get.
        if (row.source.from != From::Fishing && !row.spawn.known)
            continue;
        uint64 const key = (uint64(kind) << 32) | row.entry;
        auto it = byGiver.find(key);
        if (it == byGiver.end())
        {
            byGiver[key] = found.size();
            found.push_back(std::move(row));
        }
        else if (row.source.chance > found[it->second].source.chance)
            found[it->second].source.chance = row.source.chance;
    } while (result->NextRow());
    return found;
}

// The name, the levels and the zone of a source the query found. False: the giver is not in the game's data.
bool Describe(Found& row, uint8 locale)
{
    Source& s = row.source;
    switch (s.from)
    {
        case From::Fishing:
            s.zone = AreaName(row.entry, locale);
            return !s.zone.empty();
        case From::Object:
        {
            GameObjectTemplate const* object = sObjectMgr->GetGameObjectTemplate(row.entry);
            if (!object || object->name.empty())
                return false;
            s.name = object->name;
            break;
        }
        default:
        {
            CreatureTemplate const* creature = sObjectMgr->GetCreatureTemplate(row.entry);
            if (!creature || creature->Name.empty())
                return false;
            s.name = creature->Name;
            s.minLevel = creature->minlevel;
            s.maxLevel = creature->maxlevel;
            s.elite = creature->rank != CREATURE_ELITE_NORMAL;
            break;
        }
    }
    s.zone = ZoneAt(row.spawn.map, row.spawn.x, row.spawn.y, row.spawn.z, locale);
    return true;
}

// ---------------------------------------------------------------- what the server holds in memory

char const* KindOf(ItemTemplate const* proto)
{
    switch (proto->Class)
    {
        case ITEM_CLASS_CONSUMABLE: return "a consumable";
        case ITEM_CLASS_CONTAINER: return "a bag";
        case ITEM_CLASS_WEAPON: return "a weapon";
        case ITEM_CLASS_GEM: return "a gem";
        case ITEM_CLASS_ARMOR: return "a piece of armor";
        case ITEM_CLASS_REAGENT: return "a reagent";
        case ITEM_CLASS_PROJECTILE: return "ammo";
        case ITEM_CLASS_TRADE_GOODS: return "a trade good";
        case ITEM_CLASS_RECIPE: return "a recipe";
        case ITEM_CLASS_QUIVER: return "a quiver";
        case ITEM_CLASS_QUEST: return "a quest item";
        case ITEM_CLASS_KEY: return "a key";
        case ITEM_CLASS_GLYPH: return "a glyph";
        default: return "";
    }
}

std::string SpellName(SpellInfo const* spell, uint8 locale)
{
    char const* name = locale < TOTAL_LOCALES ? spell->SpellName[locale] : nullptr;
    if (!name || !*name)
        name = spell->SpellName[LOCALE_enUS];
    return name ? name : "";
}

void AddOnce(std::vector<std::string>& names, std::string const& name, size_t most)
{
    if (!name.empty() && names.size() < most && std::find(names.begin(), names.end(), name) == names.end())
        names.push_back(name);
}

// The recipes that make the item (a source each, named by their profession) and the things the item is a reagent for.
void ReadSpells(uint32 itemId, uint8 locale, ItemFacts& facts)
{
    std::set<std::string> crafts;
    for (uint32 id = 1; id < sSpellMgr->GetSpellInfoStoreSize(); ++id)
    {
        SpellInfo const* spell = sSpellMgr->GetSpellInfo(id);
        if (!spell)
            continue;
        uint32 made = 0;
        for (SpellEffectInfo const& effect : spell->GetEffects())
            if (effect.Effect == SPELL_EFFECT_CREATE_ITEM && effect.ItemType)
                made = effect.ItemType;
        if (made == itemId && crafts.size() < 2)
        {
            std::string name = SpellName(spell, locale);
            SkillLineAbilityMapBounds const skills = sSpellMgr->GetSkillLineAbilityMapBounds(id);
            if (skills.first != skills.second)
                if (SkillLineEntry const* skill = sSkillLineStore.LookupEntry(skills.first->second->SkillLine))
                    name = Localized(skill->name, locale);
            if (!name.empty())
                crafts.insert(name);
        }
        for (int32 reagent : spell->Reagent)
            if (reagent == int32(itemId))
            {
                ItemTemplate const* product = made ? sObjectMgr->GetItemTemplate(made) : nullptr;
                AddOnce(facts.makes, product ? ChatHelper::FormatItem(product) : SpellName(spell, locale), 4);
                break;
            }
    }
    for (std::string const& craft : crafts)
    {
        Source source;
        source.from = From::Craft;
        source.name = craft;
        facts.sources.push_back(source);
    }
}

// The quests that ask for the item, and the ones that reward it.
void ReadQuests(uint32 itemId, ItemFacts& facts)
{
    uint32 rewards = 0;
    for (auto const& [id, quest] : sObjectMgr->GetQuestTemplates())
    {
        if (!quest)
            continue;
        for (uint32 required : quest->RequiredItemId)
            if (required == itemId)
            {
                AddOnce(facts.neededFor, ChatHelper::FormatQuest(quest), 3);
                break;
            }
        bool rewarded = false;
        for (uint32 reward : quest->RewardItemId)
            rewarded = rewarded || reward == itemId;
        for (uint32 reward : quest->RewardChoiceItemId)
            rewarded = rewarded || reward == itemId;
        if (rewarded && rewards < 2)
        {
            ++rewards;
            Source source;
            source.from = From::Quest;
            source.name = ChatHelper::FormatQuest(quest);
            facts.sources.push_back(source);
        }
    }
}

ItemFacts Build(uint32 itemId, uint8 locale, QueryResult result)
{
    ItemFacts facts;
    ItemTemplate const* proto = sObjectMgr->GetItemTemplate(itemId);
    if (!proto)
        return facts;
    facts.name = ChatHelper::FormatItem(proto);
    facts.kind = KindOf(proto);
    facts.requiredLevel = proto->RequiredLevel;
    for (_Spell const& itemSpell : proto->Spells)
    {
        SpellInfo const* spell = itemSpell.SpellId > 0 ? sSpellMgr->GetSpellInfo(uint32(itemSpell.SpellId)) : nullptr;
        if (!spell || !facts.use.empty())
            continue;
        if (itemSpell.SpellTrigger == ITEM_SPELLTRIGGER_ON_USE)
            facts.use = "Use: " + SpellName(spell, locale);
        else if (itemSpell.SpellTrigger == ITEM_SPELLTRIGGER_ON_EQUIP)
            facts.use = "Equip: " + SpellName(spell, locale);
    }
    if (facts.use.empty() && !proto->Description.empty())
        facts.use = proto->Description;
    if (proto->ItemSet)
        if (ItemSetEntry const* set = sItemSetStore.LookupEntry(proto->ItemSet))
            facts.set = Localized(set->name, locale);
    if (proto->StartQuest)
        if (Quest const* quest = sObjectMgr->GetQuestTemplate(proto->StartQuest))
            facts.starts = ChatHelper::FormatQuest(quest);

    // The best of the loot rows first, so that only a handful of places are looked up on the map.
    std::vector<Found> found = ReadRows(result);
    std::stable_sort(found.begin(), found.end(), [](Found const& a, Found const& b)
    {
        if ((a.source.from == From::Vendor) != (b.source.from == From::Vendor))
            return a.source.from == From::Vendor;
        return FarmScore(a.source) > FarmScore(b.source);
    });
    for (Found& row : found)
    {
        if (facts.sources.size() >= SOURCES_KEPT)
            break;
        if (Describe(row, locale))
            facts.sources.push_back(row.source);
    }
    ReadSpells(itemId, locale, facts);
    ReadQuests(itemId, facts);
    Rank(facts.sources);
    return facts;
}

// ---------------------------------------------------------------- quests

char const* RankName(ReputationRank rank)
{
    switch (rank)
    {
        case REP_HATED: return "Hated";
        case REP_HOSTILE: return "Hostile";
        case REP_UNFRIENDLY: return "Unfriendly";
        case REP_NEUTRAL: return "Neutral";
        case REP_FRIENDLY: return "Friendly";
        case REP_HONORED: return "Honored";
        case REP_REVERED: return "Revered";
        case REP_EXALTED: return "Exalted";
        default: return "";
    }
}

// The quests that must be done before `quest`, as the server checks them.
std::vector<Quest const*> DoneBefore(Quest const* quest)
{
    std::vector<Quest const*> before;
    for (int32 id : quest->prevQuests)
        if (id > 0)
            if (Quest const* prev = sObjectMgr->GetQuestTemplate(uint32(id)))
                before.push_back(prev);
    return before;
}

// Who gives the quest, and the zone of one of its spawns.
void ReadGiver(uint32 questId, uint8 locale, QuestFacts& facts)
{
    for (auto const& [creatureEntry, quest] : *sObjectMgr->GetCreatureQuestRelationMap())
    {
        if (quest != questId)
            continue;
        CreatureTemplate const* creature = sObjectMgr->GetCreatureTemplate(creatureEntry);
        if (!creature)
            continue;
        facts.giver = creature->Name;
        for (auto const& [spawnId, data] : sObjectMgr->GetAllCreatureData())
            if (data.id == creatureEntry)
            {
                facts.giverZone = ZoneAt(data.mapid, data.posX, data.posY, data.posZ, locale);
                break;
            }
        return;
    }
    for (auto const& [objectEntry, quest] : *sObjectMgr->GetGOQuestRelationMap())
    {
        if (quest != questId)
            continue;
        if (GameObjectTemplate const* object = sObjectMgr->GetGameObjectTemplate(objectEntry))
        {
            facts.giver = object->name;
            return;
        }
    }
}
}  // namespace

void LookupItem(uint32 itemId, uint8 locale, ItemDone done)
{
    if (!done)
        return;
    uint64 const nowMs = GameTime::GetGameTimeMS().count();
    if (!sObjectMgr->GetItemTemplate(itemId))
    {
        done(ItemFacts());
        return;
    }
    if (auto it = cache.find(itemId); it != cache.end() && nowMs <= it->second.atMs + TOPIC_MS)
    {
        ItemFacts const facts = it->second.facts;
        done(facts);
        return;
    }
    std::vector<ItemDone>& asked = waiting[itemId];
    asked.push_back(std::move(done));
    if (asked.size() > 1)
        return;
    queries.AddCallback(WorldDatabase.AsyncQuery(LootQuery(itemId)).WithCallback([itemId, locale](QueryResult result)
    {
        ItemFacts const facts = Build(itemId, locale, result);
        if (cache.size() >= CACHE_MAX)
            cache.clear();
        cache[itemId] = {facts, uint64(GameTime::GetGameTimeMS().count())};
        std::vector<ItemDone> asked;
        if (auto it = waiting.find(itemId); it != waiting.end())
        {
            asked = std::move(it->second);
            waiting.erase(it);
        }
        LOG_DEBUG("playerbots.coa", "CoaItemAsk: item {} has {} sources", itemId, facts.sources.size());
        for (ItemDone const& tell : asked)
            tell(facts);
    }));
}

QuestFacts LookupQuest(uint32 questId, uint8 locale)
{
    QuestFacts facts;
    Quest const* quest = sObjectMgr->GetQuestTemplate(questId);
    if (!quest)
        return facts;
    facts.name = ChatHelper::FormatQuest(quest);
    facts.minLevel = quest->GetMinLevel();
    facts.level = quest->GetQuestLevel();

    // The quests right before it; a single one is followed back, so that the answer names the chain from its start.
    std::vector<Quest const*> before = DoneBefore(quest);
    if (before.size() > 1)
    {
        facts.anyOfBefore = true;
        for (Quest const* prev : before)
            facts.anyOfBefore = facts.anyOfBefore && prev->GetExclusiveGroup() > 0 &&
                                prev->GetExclusiveGroup() == before.front()->GetExclusiveGroup();
    }
    for (uint32 depth = 0; before.size() == 1 && depth < 3; ++depth)
    {
        std::vector<Quest const*> const earlier = DoneBefore(before.front());
        if (earlier.size() != 1 || earlier.front() == quest ||
            std::find(before.begin(), before.end(), earlier.front()) != before.end())
            break;
        before.insert(before.begin(), earlier.front());
    }
    for (Quest const* prev : before)
        facts.before.push_back(ChatHelper::FormatQuest(prev));

    if (facts.minLevel > 1)
        facts.needs.push_back("level " + std::to_string(facts.minLevel));
    if (uint32 const classes = quest->GetRequiredClasses())
    {
        std::vector<std::string> names;
        for (ChrClassesEntry const* cls : sChrClassesStore)
            if (cls && cls->ClassID && cls->ClassID <= 32 && (classes & (1u << (cls->ClassID - 1))))
                names.push_back(Localized(cls->name, locale));
        if (!names.empty() && names.size() <= 3)
            facts.needs.push_back(List(names, 3, "or") + " only");
    }
    if (uint32 const skillId = quest->GetRequiredSkill())
        if (SkillLineEntry const* skill = sSkillLineStore.LookupEntry(skillId))
            facts.needs.push_back(Localized(skill->name, locale) +
                                  (quest->GetRequiredSkillValue() > 1
                                       ? " " + std::to_string(quest->GetRequiredSkillValue())
                                       : std::string()));
    if (uint32 const factionId = quest->GetRequiredMinRepFaction())
        if (FactionEntry const* faction = sFactionStore.LookupEntry(factionId))
            facts.needs.push_back(std::string(RankName(ReputationMgr::ReputationToRank(quest->GetRequiredMinRepValue()))) +
                                  " with " + Localized(faction->name, locale));

    ReadGiver(questId, locale, facts);
    if (facts.giver.empty() && quest->GetSrcItemId())
        if (ItemTemplate const* item = sObjectMgr->GetItemTemplate(quest->GetSrcItemId()))
            facts.giver = "the item " + ChatHelper::FormatItem(item);
    if (uint32 const nextId = quest->GetNextQuestInChain())
        if (Quest const* next = sObjectMgr->GetQuestTemplate(nextId))
            facts.next = ChatHelper::FormatQuest(next);
    return facts;
}

void Update() { queries.ProcessReadyCallbacks(); }
}  // namespace CoaItemAsk
