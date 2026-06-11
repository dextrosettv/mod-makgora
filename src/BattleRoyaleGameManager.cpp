#include "BattleRoyaleGameManager.h"
#include "BattleRoyaleZoneManager.h"
#include "BattleRoyalePlayerManager.h"

#include "Config.h"
#include "WorldSessionMgr.h"
#include "Player.h"
#include "ObjectAccessor.h"
#include "Log.h"

#include <sstream>

BattleRoyaleGameManager* BattleRoyaleGameManager::instance()
{
    static BattleRoyaleGameManager _instance;
    return &_instance;
}

void BattleRoyaleGameManager::Initialize()
{
    LoadConfig();
    LOG_INFO("module", "BattleRoyale: Initializing — starting first intermission ({} min).", _intermissionMs / 60000);
    StartIntermission();
}

void BattleRoyaleGameManager::LoadConfig()
{
    _roundIntervalMs       = sConfigMgr->GetOption<uint32>("BattleRoyale.RoundIntervalMinutes", 20) * 60 * 1000;
    _intermissionMs        = sConfigMgr->GetOption<uint32>("BattleRoyale.IntermissionMinutes", 15) * 60 * 1000;
    _warnSeconds           = sConfigMgr->GetOption<uint32>("BattleRoyale.AnnouncementWarnSeconds", 60);
    _zoneWipePercent       = sConfigMgr->GetOption<uint32>("BattleRoyale.ZoneWipePercent", 50);
    _startingLevel         = sConfigMgr->GetOption<uint32>("BattleRoyale.StartingLevel", 60);
    _maxItemId             = sConfigMgr->GetOption<uint32>("BattleRoyale.MaxItemId", 24000);
    _lootMinItems          = sConfigMgr->GetOption<uint32>("BattleRoyale.LootMinItems", 1);
    _lootMaxItems          = sConfigMgr->GetOption<uint32>("BattleRoyale.LootMaxItems", 3);
    _lootRarityBias        = sConfigMgr->GetOption<uint32>("BattleRoyale.LootRarityBias", 10);
    _playerLootBagPercent  = sConfigMgr->GetOption<uint32>("BattleRoyale.PlayerLootBagPercent", 50);
    _disableGold           = sConfigMgr->GetOption<bool>("BattleRoyale.DisableGold", true);
    _freeVendors           = sConfigMgr->GetOption<bool>("BattleRoyale.FreeVendors", true);
    _disableDurabilityLoss = sConfigMgr->GetOption<bool>("BattleRoyale.DisableDurabilityLoss", true);
    _disableMail           = sConfigMgr->GetOption<bool>("BattleRoyale.DisableMail", true);
    _disableAH             = sConfigMgr->GetOption<bool>("BattleRoyale.DisableAuctionHouse", true);
    _disableSoulbinding    = sConfigMgr->GetOption<bool>("BattleRoyale.DisableSoulbinding", true);
    _disableParties        = sConfigMgr->GetOption<bool>("BattleRoyale.DisableParties", true);
    _disableBGs            = sConfigMgr->GetOption<bool>("BattleRoyale.DisableBattlegrounds", true);
    _disableInstances      = sConfigMgr->GetOption<bool>("BattleRoyale.DisableInstances", true);
    _disableHearthstone    = sConfigMgr->GetOption<bool>("BattleRoyale.DisableHearthstone", true);
    _disableDKs            = sConfigMgr->GetOption<bool>("BattleRoyale.DisableDeathKnights", true);

    std::string capitalStr = sConfigMgr->GetOption<std::string>(
        "BattleRoyale.CapitalZoneIds", "1637,1519,1537,1657,1638,1497");
    _capitalZones.clear();
    std::stringstream ss(capitalStr);
    std::string token;
    while (std::getline(ss, token, ','))
    {
        try { _capitalZones.insert(std::stoul(token)); }
        catch (...) {}
    }
}

void BattleRoyaleGameManager::Update(uint32 diff)
{
    switch (_state)
    {
        case BRState::INTERMISSION:
        {
            if (_phaseTimer <= diff)
                StartRound();
            else
            {
                _phaseTimer -= diff;
                static const std::vector<uint32> thresholds = {300000, 120000, 60000, 30000, 10000};
                for (uint32 t : thresholds)
                {
                    if (_phaseTimer + diff > t && _phaseTimer <= t)
                    {
                        uint32 s = t / 1000;
                        std::string msg = s >= 60
                            ? "|cffFFD700[Mak'gora]|r A new round begins in " + std::to_string(s / 60) + " minute(s)!"
                            : "|cffFFD700[Mak'gora]|r A new round begins in " + std::to_string(s) + " seconds!";
                        BroadcastMessage(msg);
                    }
                }
            }
            break;
        }
        case BRState::ACTIVE:
        {
            if (_wipeTimer <= diff)
            {
                _isGracePeriod = false;
                sBRZone->ExecuteZoneWipe();
                _wipeTimer = _roundIntervalMs;
                if (sBRZone->OnlyFinalZoneRemains())
                    StartEndgame();
            }
            else
                _wipeTimer -= diff;
            break;
        }
        case BRState::ENDGAME:
        {
            if (_inSuddenDeath)
            {
                if (_suddenDeathTimer <= diff)
                {
                    _inSuddenDeath = false;
                    BroadcastMessage("|cffFF0000[Mak'gora]|r Sudden Death has expired! All remaining combatants in the final zone are eliminated!");
                    sBRPlayer->KillAllInFinalZone();
                    DeclareWinner(ObjectGuid::Empty);
                }
                else
                {
                    _suddenDeathTimer -= diff;
                    static const std::vector<uint32> sdThresholds = {300000, 120000, 60000, 30000, 10000};
                    for (uint32 t : sdThresholds)
                        if (_suddenDeathTimer + diff > t && _suddenDeathTimer <= t)
                            BroadcastMessage("|cffFF0000[Mak'gora]|r Sudden Death ends in " + std::to_string(t / 1000) + " seconds!");
                }
            }
            else
            {
                if (_endgameTimer <= diff)
                {
                    uint32 count = sBRPlayer->CountPlayersInFinalZone();
                    if (count == 0)
                        DeclareWinner(ObjectGuid::Empty);
                    else if (count == 1)
                        DeclareWinner(sBRPlayer->GetPlayerInFinalZone());
                    else
                    {
                        _inSuddenDeath = true;
                        _suddenDeathTimer = 10 * 60 * 1000;
                        BroadcastMessage("|cffFF4500[Mak'gora]|r Multiple warriors remain in the final zone! SUDDEN DEATH — 10 minutes to decide the champion!");
                    }
                }
                else
                {
                    _endgameTimer -= diff;
                    static const std::vector<uint32> thresholds = {300000, 120000, 60000, 30000, 10000};
                    for (uint32 t : thresholds)
                        if (_endgameTimer + diff > t && _endgameTimer <= t)
                            BroadcastMessage("|cffFFD700[Mak'gora]|r Final zone closes in " + std::to_string(t >= 60000 ? t/60000 : t/1000) + (t >= 60000 ? " minute(s)!" : " seconds!"));
                }
            }
            break;
        }
    }
}

void BattleRoyaleGameManager::TransitionTo(BRState newState)
{
    BRState old = _state;
    _state = newState;
    for (auto& cb : _stateCallbacks)
        cb(old, newState);
}

void BattleRoyaleGameManager::StartIntermission()
{
    LOG_INFO("module", "BattleRoyale: Entering INTERMISSION.");
    _phaseTimer = _intermissionMs;
    TransitionTo(BRState::INTERMISSION);
    BroadcastMessage("|cffFFD700[Mak'gora]|r Intermission has begun. Flight masters are grounded. Assign your talents!");
    sBRZone->OnIntermissionStart();
    sBRPlayer->OnIntermissionStart();
}

void BattleRoyaleGameManager::StartRound()
{
    LOG_INFO("module", "BattleRoyale: Entering ACTIVE round.");
    _wipeTimer = _roundIntervalMs;
    _isGracePeriod = true;
    TransitionTo(BRState::ACTIVE);
    sBRZone->OnRoundStart();
    sBRPlayer->OnRoundStart();
    BroadcastMessage("|cffFF0000[Mak'gora]|r A new round has begun! Grace period active — no zones will fall yet. Prepare yourselves!");
    std::string continent = (sBRZone->GetFinalZoneMapId() == 0) ? "Eastern Kingdoms" : "Kalimdor";
    BroadcastMessage("|cffFFD700[Mak'gora]|r The final battle will take place somewhere in |cffFFFFFF" + continent + "|r. Choose your path wisely!");
    // Preview first wave immediately at round start
    sBRZone->PreviewNextWipe(_roundIntervalMs / 60000);
    BroadcastSound(8463);
}

void BattleRoyaleGameManager::StartEndgame()
{
    LOG_INFO("module", "BattleRoyale: Entering ENDGAME.");
    _endgameTimer     = _roundIntervalMs;
    _inSuddenDeath    = false;
    _suddenDeathTimer = 0;
    TransitionTo(BRState::ENDGAME);
    std::string zoneName   = sBRZone->GetFinalZoneName();
    std::string continent  = (sBRZone->GetFinalZoneMapId() == 0) ? "Eastern Kingdoms" : "Kalimdor";
    BroadcastMessage("|cffFF4500[Mak'gora]|r THE FINAL ZONE IS: |cffFFFFFF" + zoneName +
                     "|r (" + continent + ")! Last survivor wins! You have " +
                     std::to_string(_roundIntervalMs / 60000) + " minutes!");
}
void BattleRoyaleGameManager::DeclareWinner(ObjectGuid playerGuid)
{
    if (!playerGuid)
    {
        BroadcastMessage("|cffFFD700[Mak'gora]|r No survivors in the final zone. No winner this round.");
        BroadcastSound(9373);
        StartIntermission();
        return;
    }

    Player* winner = ObjectAccessor::FindPlayer(playerGuid);
    std::string name = winner ? winner->GetName() : "Unknown";
    BroadcastMessage("|cffFFD700[Mak'gora]|r |cffFFFFFF" + name + "|r has won the Mak'gora!");
    sBRPlayer->HandleWinner(playerGuid);
    BroadcastSound(9376);
    StartIntermission();
}

void BattleRoyaleGameManager::RegisterStateCallback(BRStateChangeCallback cb)
{
    _stateCallbacks.push_back(std::move(cb));
}

void BattleRoyaleGameManager::BroadcastMessage(const std::string& msg)
{
    sWorldSessionMgr->SendServerMessage(SERVER_MSG_STRING, msg);
}

void BattleRoyaleGameManager::BroadcastSound(uint32 soundId)
{
    auto const& sessions = sWorldSessionMgr->GetAllSessions();
    for (auto const& [key, session] : sessions)
    {
        Player* player = session->GetPlayer();
        if (player)
            player->PlayDirectSound(soundId, player);
    }
}
