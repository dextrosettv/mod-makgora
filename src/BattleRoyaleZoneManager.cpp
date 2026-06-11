#include "BattleRoyaleZoneManager.h"
#include "BattleRoyaleGameManager.h"

#include "DatabaseEnv.h"
#include "WorldSessionMgr.h"
#include "Map.h"
#include "Weather.h"
#include "MapMgr.h"
#include "Player.h"
#include "Creature.h"
#include "ObjectAccessor.h"
#include "Log.h"

#include <algorithm>
#include <random>
#include <sstream>

BattleRoyaleZoneManager* BattleRoyaleZoneManager::instance()
{
    static BattleRoyaleZoneManager _instance;
    return &_instance;
}

void BattleRoyaleZoneManager::Initialize()
{
    LoadZonesFromDB();
    LOG_INFO("module", "BattleRoyale: ZoneManager initialized with {} valid zones.", _allZones.size());
}

void BattleRoyaleZoneManager::LoadZonesFromDB()
{
    _allZones.clear();
    _zoneInfoMap.clear();
    const auto& capitals = sBRGame->GetCapitalZones();

    // Hardcoded vanilla EK/Kalimdor zones { zoneId, name, mapId }
    static const std::vector<BRZoneInfo> vanillaZones = {
        // Eastern Kingdoms (map 0)
        { 1,    "Dun Morogh",           0 },
        { 8,    "Badlands",             0 },
        { 10,   "Duskwood",             0 },
        { 11,   "Wetlands",             0 },
        { 12,   "Elwynn Forest",        0 },
        { 17,   "Arathi Highlands",     0 },
        { 26,   "Blackrock Mountain",   0 },
        { 28,   "Western Plaguelands",  0 },
        { 33,   "Stranglethorn Vale",   0 },
        { 36,   "Alterac Mountains",    0 },
        { 38,   "Loch Modan",           0 },
        { 40,   "Westfall",             0 },
        { 41,   "Deadwind Pass",        0 },
        { 44,   "Redridge Mountains",   0 },
        { 45,   "Searing Gorge",        0 },
        { 46,   "Burning Steppes",      0 },
        { 47,   "The Hinterlands",      0 },
        { 85,   "Tirisfal Glades",      0 },
        { 130,  "Silverpine Forest",    0 },
        { 139,  "Eastern Plaguelands",  0 },
        { 267,  "Hillsbrad Foothills",  0 },
        { 3430, "Eversong Woods",       0 },
        { 3433, "Ghostlands",           0 },
        // Kalimdor (map 1)
        { 14,   "Dustwallow Marsh",     1 },
        { 16,   "Azshara",              1 },
        { 141,  "Teldrassil",           1 },
        { 148,  "Darkshore",            1 },
        { 215,  "Mulgore",              1 },
        { 331,  "Ashenvale",            1 },
        { 357,  "Feralas",              1 },
        { 361,  "Felwood",              1 },
        { 362,  "Moonglade",            1 },
        { 400,  "Thousand Needles",     1 },
        { 405,  "Desolace",             1 },
        { 406,  "Stonetalon Mountains", 1 },
        { 440,  "Tanaris",              1 },
        { 490,  "Un'Goro Crater",       1 },
        { 618,  "Winterspring",         1 },
        { 796,  "Silithus",             1 },
        { 1134, "Durotar",              1 },
        { 1411, "The Barrens",          1 },
        { 3524, "Azuremyst Isle",       1 },
        { 3525, "Bloodmyst Isle",       1 },
    };

    for (auto const& info : vanillaZones)
    {
        if (capitals.count(info.zoneId))
            continue;
        if (_zoneInfoMap.count(info.zoneId))
            continue;
        _allZones.push_back(info);
        _zoneInfoMap[info.zoneId] = info;
    }

    LOG_INFO("module", "BattleRoyale: Loaded {} playable zones.", _allZones.size());
}

void BattleRoyaleZoneManager::OnRoundStart()
{
    _burntZones.clear();
    _activeZones.clear();

    for (auto& info : _allZones)
        _activeZones.insert(info.zoneId);

    SelectFinalZone();

    for (auto& info : _allZones)
        EnableRespawnsInZone(info.zoneId, info.mapId);

    LOG_INFO("module", "BattleRoyale: Round started. {} active zones.", _activeZones.size());
}

void BattleRoyaleZoneManager::OnIntermissionStart()
{
    for (auto& info : _allZones)
    {
        DisableRespawnsInZone(info.zoneId, info.mapId);
        KillAllCreaturesInZone(info.zoneId, info.mapId);
    }
}

void BattleRoyaleZoneManager::SelectFinalZone()
{
    if (_allZones.empty())
        return;

    static std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<size_t> dist(0, _allZones.size() - 1);
    _finalZoneId = _allZones[dist(rng)].zoneId;
    LOG_INFO("module", "BattleRoyale: Final zone selected: {} ({})", _finalZoneId, GetFinalZoneName());
}

void BattleRoyaleZoneManager::PreviewNextWipe(uint32 minutes)
{
    std::vector<uint32> candidates;
    for (uint32 zoneId : _activeZones)
        if (zoneId != _finalZoneId && !IsCapitalZone(zoneId))
            candidates.push_back(zoneId);
    if (candidates.empty())
        return;
    static std::mt19937 rng(std::random_device{}());
    std::shuffle(candidates.begin(), candidates.end(), rng);
    uint32 wipeCount = std::max(1u, (uint32)(candidates.size() * sBRGame->GetZoneWipePercent() / 100));
    candidates.resize(wipeCount);
    _nextWipeZones = candidates;
    std::string zoneList = BuildZoneListString(candidates);
    std::string msg = "|cffFF4500[Mak'gora]|r The corruption stirs... In " +
                      std::to_string(minutes) + " minute(s) these zones will fall: " + zoneList + "!";
    sBRGame->BroadcastMessage(msg);
}

void BattleRoyaleZoneManager::ExecuteZoneWipe()
{
    // Use pre-selected zones from PreviewNextWipe
    if (_nextWipeZones.empty())
        return;

    std::string zoneList = BuildZoneListString(_nextWipeZones);
    sBRGame->BroadcastMessage("|cffFF0000[Mak'gora]|r The corruption consumes: " + zoneList + "! Flee!");

    for (uint32 zoneId : _nextWipeZones)
        WipeZone(zoneId);
    _nextWipeZones.clear();
    if (!OnlyFinalZoneRemains())
        PreviewNextWipe(sBRGame->GetRoundIntervalMs() / 60000);
}

void BattleRoyaleZoneManager::WipeZone(uint32 zoneId)
{
    _activeZones.erase(zoneId);
    _burntZones.insert(zoneId);

    auto it = _zoneInfoMap.find(zoneId);
    uint32 mapId = (it != _zoneInfoMap.end()) ? it->second.mapId : 0;

    KillAllPlayersInZone(zoneId);
    // Set black rain weather to visually mark burnt zone
    Map* map = sMapMgr->FindBaseNonInstanceMap(mapId);
    if (map)
        map->SetZoneWeather(zoneId, WEATHER_STATE_BLACKRAIN, 1.0f);
    KillAllCreaturesInZone(zoneId, mapId);
    DisableRespawnsInZone(zoneId, mapId);
}

void BattleRoyaleZoneManager::KillAllPlayersInZone(uint32 zoneId)
{
    auto const& sessions = sWorldSessionMgr->GetAllSessions();
    for (auto const& [key, session] : sessions)
    {
        Player* player = session->GetPlayer();
        if (!player || !player->IsAlive())
            continue;
        if (player->GetZoneId() != zoneId)
            continue;
        player->SendSystemMessage("|cffFF0000This zone has been consumed by corruption! The damage will kill you!|r");
    }
}

void BattleRoyaleZoneManager::KillAllCreaturesInZone(uint32 /*zoneId*/, uint32 mapId)
{
    Map* map = sMapMgr->FindBaseNonInstanceMap(mapId);
    if (!map)
        return;

    // Placeholder — creatures in burnt zones are killed on spawn via HandleCreatureSpawnInBurntZone
    // A full implementation would use grid visitor to kill existing creatures
    (void)map;
}

void BattleRoyaleZoneManager::DisableRespawnsInZone(uint32 zoneId, uint32 mapId)
{
    WorldDatabase.Execute(
        "UPDATE creature SET spawntimesecs = 999999 WHERE zoneId = {} AND map = {}",
        zoneId, mapId);
    WorldDatabase.Execute(
        "UPDATE gameobject SET spawntimesecs = 999999 WHERE zoneId = {} AND map = {}",
        zoneId, mapId);
}

void BattleRoyaleZoneManager::EnableRespawnsInZone(uint32 zoneId, uint32 mapId)
{
    WorldDatabase.Execute(
        "UPDATE creature SET spawntimesecs = 300 WHERE zoneId = {} AND map = {} AND spawntimesecs = 999999",
        zoneId, mapId);
    WorldDatabase.Execute(
        "UPDATE gameobject SET spawntimesecs = 300 WHERE zoneId = {} AND map = {} AND spawntimesecs = 999999",
        zoneId, mapId);
    CharacterDatabase.Execute(
        "DELETE FROM creature_respawn WHERE mapId = {} AND instanceId = 0", mapId);
    CharacterDatabase.Execute(
        "DELETE FROM gameobject_respawn WHERE mapId = {} AND instanceId = 0", mapId);
    Map* map = sMapMgr->FindBaseNonInstanceMap(mapId);
    if (map)
        map->SetZoneWeather(zoneId, WEATHER_STATE_FINE, 0.0f);
}

void BattleRoyaleZoneManager::ApplyFatigue(Player* player)
{
    if (!player || !player->IsAlive())
        return;
    if (!IsZoneBurnt(player->GetZoneId()))
        return;
    if (IsCapitalZone(player->GetZoneId()))
        return;
}

void BattleRoyaleZoneManager::HandleCreatureSpawnInBurntZone(Creature* creature)
{
    if (!creature || !IsZoneBurnt(creature->GetZoneId()))
        return;
    creature->setDeathState(DeathState::JustDied);
    creature->RemoveCorpse(false);
}

bool BattleRoyaleZoneManager::IsZoneBurnt(uint32 zoneId) const
{
    return _burntZones.count(zoneId) > 0;
}

bool BattleRoyaleZoneManager::IsCapitalZone(uint32 zoneId) const
{
    return sBRGame->GetCapitalZones().count(zoneId) > 0;
}

bool BattleRoyaleZoneManager::OnlyFinalZoneRemains() const
{
    if (_activeZones.empty())
        return false;
    return _activeZones.size() == 1 && _activeZones.count(_finalZoneId) > 0;
}

std::string BattleRoyaleZoneManager::GetFinalZoneName() const
{
    auto it = _zoneInfoMap.find(_finalZoneId);
    return (it != _zoneInfoMap.end()) ? it->second.zoneName : std::to_string(_finalZoneId);
}

std::string BattleRoyaleZoneManager::BuildZoneListString(const std::vector<uint32>& zones)
{
    std::string result;
    for (size_t i = 0; i < zones.size(); ++i)
    {
        auto it = _zoneInfoMap.find(zones[i]);
        result += (it != _zoneInfoMap.end()) ? it->second.zoneName : std::to_string(zones[i]);
        if (i + 1 < zones.size())
            result += ", ";
    }
    return result;
}

