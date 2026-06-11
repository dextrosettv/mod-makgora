#ifndef BATTLE_ROYALE_LOOT_MANAGER_H
#define BATTLE_ROYALE_LOOT_MANAGER_H

#include "ScriptMgr.h"
#include "LootMgr.h"

#include <vector>
#include <unordered_map>

struct BRItemEntry
{
    uint32 itemId;
    uint32 quality;
    float  weight;
};

class BattleRoyaleLootManager
{
public:
    static BattleRoyaleLootManager* instance();

    void Initialize();
    void InjectRandomLoot(Loot* loot, uint32 minItems, uint32 maxItems);
    void PopulatePlayerCorpseLoot(Player* victim, Loot* loot);
    static void StripSoulbind(Item* item);

private:
    BattleRoyaleLootManager() = default;

    void    BuildItemPool();
    uint32  RollRandomItem();
    float   QualityWeight(uint32 quality) const;

    std::vector<BRItemEntry> _itemPool;
    std::vector<float>       _weights;
    float                    _totalWeight = 0.0f;
};

#define sBRLoot BattleRoyaleLootManager::instance()

#endif
