#ifndef BATTLE_ROYALE_PLAYER_MANAGER_H
#define BATTLE_ROYALE_PLAYER_MANAGER_H

#include "ScriptMgr.h"
#include "ObjectGuid.h"

#include <unordered_map>
#include <unordered_set>
#include <string>

static constexpr uint32 ITEM_LARGE_KNAPSACK = 3914;
static constexpr uint32 SPELL_HEARTHSTONE   = 8690;

struct Position4
{
    float x, y, z, o;
    uint32 mapId;
};

static constexpr Position4 POS_ORGRIMMAR = { 1676.71f, -4315.29f, 61.72f, 0.89f, 1 };
static constexpr Position4 POS_STORMWIND = { -8833.37f, 628.62f,  94.00f, 0.0f,  0 };

struct BRPlayerState
{
    bool   isDead        = false;
    bool   isWinner      = false;
    bool   wasInCapital  = false;
    uint32 victoryCount  = 0;
};

class BattleRoyalePlayerManager
{
public:
    static BattleRoyalePlayerManager* instance();

    void Initialize();
    void OnRoundStart();
    void OnIntermissionStart();

    void SetupNewCharacter(Player* player);
    void OnPlayerDeath(Player* player);
    bool CanResurrect(Player* player);
    void OnPlayerZoneChange(Player* player, uint32 newZone);
    void OnPlayerLogin(Player* player);
    void OnPlayerUpdate(Player* player, uint32 diff);
    void HandleWinner(ObjectGuid guid);
    void CheckEndgameCondition();
    uint32      CountPlayersInFinalZone();
    ObjectGuid  GetPlayerInFinalZone();
    void        KillAllInFinalZone();
    void ResetPlayerGear(Player* player);
    void TeleportToFactionCapital(Player* player);
    bool IsDeadSpectator(ObjectGuid guid) const;
    void LoadVictoryCount(Player* player);
    void SaveVictoryCount(Player* player);

private:
    BattleRoyalePlayerManager() = default;

    void SetGhostState(Player* player);
    void GrantAllFlightPaths(Player* player);
    void LearnAllClassSpells(Player* player);
    void MaxWeaponSkills(Player* player);
    void GiveStartingBags(Player* player);
    void StripPlayerGear(Player* player);
    void ApplyVictoryBuff(Player* player, uint32 count);

    std::unordered_map<ObjectGuid, BRPlayerState> _playerStates;
    std::unordered_set<ObjectGuid>                _deadSpectators;
    std::unordered_map<ObjectGuid, uint32>        _zoneTickTimers;
    std::unordered_map<ObjectGuid, uint8>         _zoneDamageWarnings; // bitmask: 1=75%, 2=50%, 4=25%
};

#define sBRPlayer BattleRoyalePlayerManager::instance()

#endif
