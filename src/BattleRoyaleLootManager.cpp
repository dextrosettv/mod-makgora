#include "BattleRoyaleLootManager.h"
#include "BattleRoyaleGameManager.h"

#include "DatabaseEnv.h"
#include "ItemTemplate.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "Item.h"
#include "Bag.h"
#include "Log.h"

#include <random>
#include <cmath>

BattleRoyaleLootManager* BattleRoyaleLootManager::instance()
{
    static BattleRoyaleLootManager _instance;
    return &_instance;
}

void BattleRoyaleLootManager::Initialize()
{
    BuildItemPool();
    LOG_INFO("module", "BattleRoyale: LootManager initialized with {} items.", _itemPool.size());
}

void BattleRoyaleLootManager::BuildItemPool()
{
    _itemPool.clear();
    _weights.clear();
    _totalWeight = 0.0f;

    uint32 maxId = sBRGame->GetMaxItemId();

    QueryResult result = WorldDatabase.Query(
        "SELECT entry, Quality FROM item_template "
        "WHERE entry <= {} "
        "AND Quality BETWEEN 1 AND 5 "
        "AND bonding != 4 "
        "AND ItemLevel > 0 "
        "AND class != 12 "
        "AND name != '' "
        "AND (flags & 512) = 0 "
        "AND (flags & 16) = 0 "
        "AND name NOT LIKE '%Deprecated%' "
        "AND name NOT LIKE '%deprecated%' "
        "AND name NOT LIKE '%Test%' "
        "AND name NOT LIKE '%OLD%' "
        "AND name NOT LIKE '%DO NOT%' "
        "AND name NOT LIKE '%QA%' "
        "AND name NOT LIKE '%PH%' "
        "AND name NOT LIKE '%PVP%' "
        "ORDER BY entry ASC",
        maxId);

    if (!result)
    {
        LOG_ERROR("module", "BattleRoyale: Failed to build item pool!");
        return;
    }

    do
    {
        Field* fields  = result->Fetch();
        uint32 itemId  = fields[0].Get<uint32>();
        uint32 quality = fields[1].Get<uint32>();

        if (!sObjectMgr->GetItemTemplate(itemId))
            continue;

        float w = QualityWeight(quality);
        _itemPool.push_back({ itemId, quality, w });
        _weights.push_back(w);
        _totalWeight += w;

    } while (result->NextRow());
}

float BattleRoyaleLootManager::QualityWeight(uint32 quality) const
{
    float bias = (float)sBRGame->GetLootRarityBias();
    switch (quality)
    {
        case ITEM_QUALITY_POOR:      return std::pow(bias, 4.0f);
        case ITEM_QUALITY_NORMAL:    return std::pow(bias, 3.0f);
        case ITEM_QUALITY_UNCOMMON:  return std::pow(bias, 2.0f);
        case ITEM_QUALITY_RARE:      return bias;
        case ITEM_QUALITY_EPIC:      return 1.0f;
        case ITEM_QUALITY_LEGENDARY: return 1.0f;
        default:                     return 0.0f;
    }
}

uint32 BattleRoyaleLootManager::RollRandomItem()
{
    if (_itemPool.empty())
        return 0;

    static std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<float> dist(0.0f, _totalWeight);
    float roll = dist(rng);

    float cumulative = 0.0f;
    for (size_t i = 0; i < _itemPool.size(); ++i)
    {
        cumulative += _weights[i];
        if (roll <= cumulative)
            return _itemPool[i].itemId;
    }
    return _itemPool.back().itemId;
}

void BattleRoyaleLootManager::InjectRandomLoot(Loot* loot, uint32 minItems, uint32 maxItems)
{
    if (!loot || _itemPool.empty())
        return;
    loot->gold = 0;
    loot->loot_type = LOOT_CORPSE;

    static std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<uint32> countDist(minItems, maxItems);
    uint32 count = countDist(rng);

    for (uint32 i = 0; i < count; ++i)
    {
        uint32 itemId = RollRandomItem();
        if (!itemId)
            continue;

        LootItem lootItem;
        lootItem.itemid           = itemId;
        lootItem.count            = 1;
        lootItem.is_looted        = false;
        lootItem.is_blocked       = false;
        lootItem.freeforall       = false;
        lootItem.is_underthreshold = false;
        lootItem.needs_quest      = false;
        lootItem.randomPropertyId = 0;
        lootItem.randomSuffix     = 0;

        loot->items.push_back(lootItem);
        ++loot->unlootedCount;
    }
}

void BattleRoyaleLootManager::PopulatePlayerCorpseLoot(Player* victim, Loot* loot)
{
    if (!victim || !loot)
        return;

    loot->clear();
    loot->gold = 0;

    static std::mt19937 rng(std::random_device{}());
    uint32 bagPercent = sBRGame->GetPlayerLootBagPercent();

    // Drop all equipped items
    for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
    {
        Item* item = victim->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
        if (!item)
            continue;

        LootItem lootItem;
        lootItem.itemid           = item->GetEntry();
        lootItem.count            = item->GetCount();
        lootItem.is_looted        = false;
        lootItem.freeforall       = true;
        lootItem.is_blocked       = false;
        lootItem.needs_quest      = false;
        lootItem.randomPropertyId = item->GetItemRandomPropertyId();
        lootItem.randomSuffix     = item->GetItemSuffixFactor();

        loot->items.push_back(lootItem);
        victim->DestroyItem(INVENTORY_SLOT_BAG_0, slot, true);
    }

    // Drop percentage of bag contents
    std::uniform_int_distribution<uint32> rollDist(1, 100);

    auto tryDropSlot = [&](uint8 bag, uint8 slot)
    {
        Item* item = victim->GetItemByPos(bag, slot);
        if (!item)
            return;
        if (item->GetTemplate()->InventoryType == INVTYPE_BAG)
            return;
        if (rollDist(rng) > bagPercent)
            return;

        LootItem lootItem;
        lootItem.itemid           = item->GetEntry();
        lootItem.count            = item->GetCount();
        lootItem.is_looted        = false;
        lootItem.freeforall       = true;
        lootItem.is_blocked       = false;
        lootItem.needs_quest      = false;
        lootItem.randomPropertyId = item->GetItemRandomPropertyId();
        lootItem.randomSuffix     = item->GetItemSuffixFactor();

        loot->items.push_back(lootItem);
        victim->DestroyItem(bag, slot, true);
    };

    for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        tryDropSlot(INVENTORY_SLOT_BAG_0, slot);

    for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
    {
        Bag* pBag = victim->GetBagByPos(bag);
        if (!pBag) continue;
        for (uint32 slot = 0; slot < pBag->GetBagSize(); ++slot)
            tryDropSlot(bag, (uint8)slot);
    }

    LOG_INFO("module", "BattleRoyale: Corpse loot for {}: {} items.", victim->GetName(), loot->items.size());
}

void BattleRoyaleLootManager::StripSoulbind(Item* item)
{
    if (!item)
        return;
    item->SetBinding(false);
    item->SetState(ITEM_CHANGED, item->GetOwner());
}
