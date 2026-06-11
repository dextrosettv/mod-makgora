#ifndef BATTLE_ROYALE_GAME_MANAGER_H
#define BATTLE_ROYALE_GAME_MANAGER_H

#include "ScriptMgr.h"
#include "ObjectGuid.h"

#include <set>
#include <vector>
#include <functional>

enum class BRState
{
    INTERMISSION,
    ACTIVE,
    ENDGAME
};

using BRStateChangeCallback = std::function<void(BRState, BRState)>;

class BattleRoyaleGameManager
{
public:
    static BattleRoyaleGameManager* instance();

    void Initialize();
    void Update(uint32 diff);

    BRState GetState()       const { return _state; }
    bool IsIntermission()    const { return _state == BRState::INTERMISSION; }
    bool IsActive()          const { return _state == BRState::ACTIVE; }
    bool IsEndgame()         const { return _state == BRState::ENDGAME; }

    void RegisterStateCallback(BRStateChangeCallback cb);
    void DeclareWinner(ObjectGuid playerGuid);
    void BroadcastMessage(const std::string& msg);
    void BroadcastSound(uint32 soundId);

    uint32 GetRoundIntervalMs()       const { return _roundIntervalMs; }
    uint32 GetIntermissionMs()        const { return _intermissionMs; }
    uint32 GetWarnSeconds()           const { return _warnSeconds; }
    uint32 GetZoneWipePercent()       const { return _zoneWipePercent; }
    uint32 GetStartingLevel()         const { return _startingLevel; }
    uint32 GetMaxItemId()             const { return _maxItemId; }
    uint32 GetLootMinItems()          const { return _lootMinItems; }
    uint32 GetLootMaxItems()          const { return _lootMaxItems; }
    uint32 GetLootRarityBias()        const { return _lootRarityBias; }
    uint32 GetPlayerLootBagPercent()  const { return _playerLootBagPercent; }
    bool IsGoldDisabled()             const { return _disableGold; }
    bool AreFreeVendors()             const { return _freeVendors; }
    bool IsDurabilityLossDisabled()   const { return _disableDurabilityLoss; }
    bool IsMailDisabled()             const { return _disableMail; }
    bool IsAHDisabled()               const { return _disableAH; }
    bool IsSoulbindingDisabled()      const { return _disableSoulbinding; }
    bool ArePartiesDisabled()         const { return _disableParties; }
    bool AreBGsDisabled()             const { return _disableBGs; }
    bool AreInstancesDisabled()       const { return _disableInstances; }
    bool IsHearthstoneDisabled()      const { return _disableHearthstone; }
    bool AreDKsDisabled()             const { return _disableDKs; }
    const std::set<uint32>& GetCapitalZones() const { return _capitalZones; }

private:
    BattleRoyaleGameManager() = default;

    void LoadConfig();
    void TransitionTo(BRState newState);
    void StartIntermission();
    void StartRound();
    void StartEndgame();

    BRState _state      = BRState::INTERMISSION;
    uint32 _phaseTimer  = 0;
    uint32 _wipeTimer   = 0;
    bool   _warnFired   = false;
    uint32 _endgameCheckTimer = 0;
    uint32 _endgameTimer     = 0;
    uint32 _suddenDeathTimer = 0;
    bool   _inSuddenDeath    = false;
    bool   _isGracePeriod = true;

    std::vector<BRStateChangeCallback> _stateCallbacks;

    uint32 _roundIntervalMs       = 20 * 60 * 1000;
    uint32 _intermissionMs        = 15 * 60 * 1000;
    uint32 _warnSeconds           = 60;
    uint32 _zoneWipePercent       = 50;
    uint32 _startingLevel         = 60;
    uint32 _maxItemId             = 24000;
    uint32 _lootMinItems          = 1;
    uint32 _lootMaxItems          = 3;
    uint32 _lootRarityBias        = 10;
    uint32 _playerLootBagPercent  = 50;
    bool   _disableGold           = true;
    bool   _freeVendors           = true;
    bool   _disableDurabilityLoss = true;
    bool   _disableMail           = true;
    bool   _disableAH             = true;
    bool   _disableSoulbinding    = true;
    bool   _disableParties        = true;
    bool   _disableBGs            = true;
    bool   _disableInstances      = true;
    bool   _disableHearthstone    = true;
    bool   _disableDKs            = true;
    std::set<uint32> _capitalZones = {1637, 1519, 1537, 1657, 1638, 1497};
};

#define sBRGame BattleRoyaleGameManager::instance()

#endif
