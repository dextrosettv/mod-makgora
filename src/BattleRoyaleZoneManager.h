#ifndef BATTLE_ROYALE_ZONE_MANAGER_H
#define BATTLE_ROYALE_ZONE_MANAGER_H

#include "ScriptMgr.h"

#include <set>
#include <vector>
#include <string>
#include <unordered_map>

static constexpr uint32 BR_MAP_EASTERN_KINGDOMS  = 0;
static constexpr uint32 BR_MAP_KALIMDOR          = 1;

struct BRZoneInfo
{
    uint32      zoneId;
    std::string zoneName;
    uint32      mapId;
};

class BattleRoyaleZoneManager
{
public:
    static BattleRoyaleZoneManager* instance();

    void Initialize();
    void OnRoundStart();
    void OnIntermissionStart();

    void PreviewNextWipe(uint32 minutes);
    void ExecuteZoneWipe();

    bool IsZoneBurnt(uint32 zoneId)   const;
    bool IsCapitalZone(uint32 zoneId) const;
    bool IsFinalZone(uint32 zoneId)   const { return zoneId == _finalZoneId; }
    bool OnlyFinalZoneRemains()        const;

    uint32      GetFinalZoneId()   const { return _finalZoneId; }
    std::string GetFinalZoneName() const;
    uint32      GetFinalZoneMapId() const { auto it = _zoneInfoMap.find(_finalZoneId); return (it != _zoneInfoMap.end()) ? it->second.mapId : 0; }

    void ApplyFatigue(Player* player);
    void HandleCreatureSpawnInBurntZone(Creature* creature);

    const std::set<uint32>& GetBurntZones()  const { return _burntZones; }
    const std::set<uint32>& GetActiveZones() const { return _activeZones; }

private:
    BattleRoyaleZoneManager() = default;

    void LoadZonesFromDB();
    void SelectFinalZone();
    void WipeZone(uint32 zoneId);
    void KillAllCreaturesInZone(uint32 zoneId, uint32 mapId);
    void KillAllPlayersInZone(uint32 zoneId);
    void DisableRespawnsInZone(uint32 zoneId, uint32 mapId);
    void EnableRespawnsInZone(uint32 zoneId, uint32 mapId);
    std::string BuildZoneListString(const std::vector<uint32>& zones);

    std::vector<BRZoneInfo>                _allZones;
    std::set<uint32>                       _activeZones;
    std::set<uint32>                       _burntZones;
    std::unordered_map<uint32, BRZoneInfo> _zoneInfoMap;

    uint32 _finalZoneId = 0;
    std::vector<uint32> _nextWipeZones;
};

#define sBRZone BattleRoyaleZoneManager::instance()

#endif
