#include "BattleRoyalePlayerManager.h"
#include "BattleRoyaleGameManager.h"
#include "BattleRoyaleZoneManager.h"

#include "Player.h"
#include "Item.h"
#include "Bag.h"
#include "SpellMgr.h"
#include "Trainer.h"
#include "SpellInfo.h"
#include "DBCStores.h"
#include "ObjectAccessor.h"
#include "WorldSessionMgr.h"
#include "Log.h"
#include "DatabaseEnv.h"

BattleRoyalePlayerManager* BattleRoyalePlayerManager::instance()
{
    static BattleRoyalePlayerManager _instance;
    return &_instance;
}

void BattleRoyalePlayerManager::Initialize()
{
    LOG_INFO("module", "BattleRoyale: PlayerManager initialized.");
}

void BattleRoyalePlayerManager::OnRoundStart()
{
    auto const& sessions = sWorldSessionMgr->GetAllSessions();
    for (auto const& [key, session] : sessions)
    {
        Player* player = session->GetPlayer();
        if (!player)
            continue;

        ObjectGuid guid = player->GetGUID();
        auto& state = _playerStates[guid];


        state.isDead      = false;
        state.isWinner    = false;
        state.wasInCapital = false;
        _deadSpectators.erase(guid);

        if (!player->IsAlive())
        {
            player->ResurrectPlayer(1.0f);
            player->SpawnCorpseBones();
        }

        // Apply FFA PvP outside capitals
        if (!sBRZone->IsCapitalZone(player->GetZoneId()))
        {
            player->SetPvP(true);
            player->SetByteFlag(UNIT_FIELD_BYTES_2, 1, UNIT_BYTE2_FLAG_FFA_PVP);
        }
    }
}

void BattleRoyalePlayerManager::OnIntermissionStart()
{
    auto const& sessions = sWorldSessionMgr->GetAllSessions();
    for (auto const& [key, session] : sessions)
    {
        Player* player = session->GetPlayer();
        if (!player)
            continue;

        ObjectGuid guid = player->GetGUID();
        _playerStates[guid].wasInCapital = sBRZone->IsCapitalZone(player->GetZoneId());

        // Strip all PvP flags globally during intermission
        player->RemoveByteFlag(UNIT_FIELD_BYTES_2, 1, UNIT_BYTE2_FLAG_FFA_PVP);
        player->SetPvP(false);

        if (IsDeadSpectator(guid))
            continue;

        if (!sBRZone->IsCapitalZone(player->GetZoneId()))
            TeleportToFactionCapital(player);
    }
}

void BattleRoyalePlayerManager::SetupNewCharacter(Player* player)
{
    if (!player)
        return;

    uint32 level = sBRGame->GetStartingLevel();
    player->GiveLevel(level);
    player->InitStatsForLevel(true);

    LearnAllClassSpells(player);
    MaxWeaponSkills(player);
    GrantAllFlightPaths(player);
    GiveStartingBags(player);
    player->AddItem(49290, 1);
    player->SetTaxiCheater(true);
    TeleportToFactionCapital(player);
    LoadVictoryCount(player);

    LOG_INFO("module", "BattleRoyale: New character {} set up.", player->GetName());
}

void BattleRoyalePlayerManager::LearnAllClassSpells(Player* player)
{
    // Learn all class spells from trainers (same as .learn all_my_spells GM command)
    player->LearnDefaultSkills();
    player->learnQuestRewardedSpells();

    std::vector<Trainer::Trainer const*> const& trainers = sObjectMgr->GetClassTrainers(player->getClass());
    bool hadNew;
    do
    {
        hadNew = false;
        for (Trainer::Trainer const* trainer : trainers)
        {
            if (!trainer->IsTrainerValidForPlayer(player))
                continue;
            for (Trainer::Spell const& trainerSpell : trainer->GetSpells())
            {
                if (!trainer->CanTeachSpell(player, &trainerSpell))
                    continue;
                if (trainerSpell.IsCastable())
                    player->CastSpell(player, trainerSpell.SpellId, true);
                else
                    player->learnSpell(trainerSpell.SpellId, false);
                hadNew = true;
            }
        }
    } while (hadNew);
}

void BattleRoyalePlayerManager::MaxWeaponSkills(Player* player)
{
    // Use AC built-in — same as .levelup command, maxes all class-appropriate weapon skills
    player->UpdateSkillsToMaxSkillsForLevel();
    player->SetSkill(762, 1, 150, 150); // Riding skill at 150
}
void BattleRoyalePlayerManager::GrantAllFlightPaths(Player* player)
{
    for (uint32 i = 0; i < sTaxiNodesStore.GetNumRows(); ++i)
    {
        TaxiNodesEntry const* node = sTaxiNodesStore.LookupEntry(i);
        if (!node)
            continue;
        if (node->map_id != 0 && node->map_id != 1)
            continue;
        player->m_taxi.SetTaximaskNode(i);
    }
}

void BattleRoyalePlayerManager::GiveStartingBags(Player* player)
{
    // Remove hearthstone from default starting items
    player->DestroyItemCount(6948, 1, true);

    // Give 4x Large Knapsack directly into bag slots
    for (int i = 0; i < 4; ++i)
    {
        ItemPosCountVec dest;
        if (player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, ITEM_LARGE_KNAPSACK, 1) == EQUIP_ERR_OK)
        {
            Item* bag = player->StoreNewItem(dest, ITEM_LARGE_KNAPSACK, true);
            if (bag)
            {
                bag->SetBinding(false);
                // Equip into bag slot if possible
                player->SwapItem(bag->GetPos(), (INVENTORY_SLOT_BAG_0 << 8) | (INVENTORY_SLOT_BAG_START + i));
            }
        }
    }
}

void BattleRoyalePlayerManager::OnPlayerDeath(Player* player)
{
    if (!player)
        return;

    ObjectGuid guid = player->GetGUID();
    _playerStates[guid].isDead = true;
    _deadSpectators.insert(guid);

    player->SendSystemMessage("|cffFF0000You have died. Death is permanent this round. You are now a ghost.|r");

    if (sBRGame->IsEndgame())
        CheckEndgameCondition();

    LOG_INFO("module", "BattleRoyale: Player {} permanently died.", player->GetName());
}

bool BattleRoyalePlayerManager::CanResurrect(Player* player)
{
    if (!player)
        return true;
    if (IsDeadSpectator(player->GetGUID()) && !sBRGame->IsIntermission())
        return false;
    return true;
}

void BattleRoyalePlayerManager::OnPlayerZoneChange(Player* player, uint32 newZone)
{
    if (!player)
        return;

    if (sBRGame->IsIntermission() && !IsDeadSpectator(player->GetGUID()))
    {
        if (!sBRZone->IsCapitalZone(newZone))
        {
            player->SendSystemMessage("|cffFFFF00You cannot leave the capital during intermission.|r");
            TeleportToFactionCapital(player);
            return;
        }
    }

    if (!sBRGame->IsIntermission())
    {
        if (sBRZone->IsZoneBurnt(newZone) && !sBRZone->IsCapitalZone(newZone))
        {
            player->SendSystemMessage("|cffFF0000This zone has been consumed. You will not survive here.|r");
            sBRZone->ApplyFatigue(player);
        }
    }
}

void BattleRoyalePlayerManager::OnPlayerLogin(Player* player)
{
    if (!player)
        return;
    player->SetTaxiCheater(true);

    LoadVictoryCount(player);

    if (sBRGame->IsIntermission())
    {
        if (!IsDeadSpectator(player->GetGUID()) && !sBRZone->IsCapitalZone(player->GetZoneId()))
            TeleportToFactionCapital(player);

        // Always strip PvP on intermission login
        player->RemoveByteFlag(UNIT_FIELD_BYTES_2, 1, UNIT_BYTE2_FLAG_FFA_PVP);
        player->SetPvP(false);
    }
    else if (sBRGame->IsActive() || sBRGame->IsEndgame())
    {
        if (!sBRZone->IsCapitalZone(player->GetZoneId()))
        {
            player->SetPvP(true);
            player->SetByteFlag(UNIT_FIELD_BYTES_2, 1, UNIT_BYTE2_FLAG_FFA_PVP);
        }
    }
}

void BattleRoyalePlayerManager::OnPlayerUpdate(Player* player, uint32 diff)
{
    if (!player || !player->IsAlive())
        return;
    if (sBRGame->IsIntermission())
        return;
    if (!sBRZone->IsZoneBurnt(player->GetZoneId()))
    {
        _zoneTickTimers.erase(player->GetGUID());
        _zoneDamageWarnings.erase(player->GetGUID());
        return;
    }
    if (sBRZone->IsCapitalZone(player->GetZoneId()))
        return;
    if (player->IsInFlight())
        return;

    ObjectGuid guid = player->GetGUID();
    _zoneTickTimers[guid] += diff;
    if (_zoneTickTimers[guid] >= 1000)
    {
        _zoneTickTimers[guid] = 0;
        uint32 damage = std::max(1u, player->GetMaxHealth() / 50);
        player->DealDamage(player, player, damage, nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL, nullptr, false);

        if (!player->IsAlive())
        {
            OnPlayerDeath(player);
            return;
        }

        float pct = player->GetHealthPct();
        uint8& warned = _zoneDamageWarnings[guid];
        if (pct <= 25.0f && !(warned & 4))
        {
            warned |= 4;
            player->SendSystemMessage("|cffFF0000You are nearly dead! Flee the corruption NOW!|r");
        }
        else if (pct <= 50.0f && !(warned & 2))
        {
            warned |= 2;
            player->SendSystemMessage("|cffFF6600You are dying! The corruption consumes you!|r");
        }
        else if (pct <= 75.0f && !(warned & 1))
        {
            warned |= 1;
            player->SendSystemMessage("|cffFFFF00The corruption is draining your life force!|r");
        }
}
}


void BattleRoyalePlayerManager::CheckEndgameCondition()
{
    uint32 finalZone = sBRZone->GetFinalZoneId();
    std::vector<Player*> livingInFinal;
    auto const& sessions = sWorldSessionMgr->GetAllSessions();
    for (auto const& [key, session] : sessions)
    {
        Player* player = session->GetPlayer();
        if (!player || !player->IsAlive())
            continue;
        if (IsDeadSpectator(player->GetGUID()))
            continue;
        if (player->GetZoneId() == finalZone)
            livingInFinal.push_back(player);
    }
    if (livingInFinal.size() == 1)
        sBRGame->DeclareWinner(livingInFinal[0]->GetGUID());
    else if (livingInFinal.empty())
        sBRGame->DeclareWinner(ObjectGuid::Empty);
}

uint32 BattleRoyalePlayerManager::CountPlayersInFinalZone()
{
    uint32 finalZone = sBRZone->GetFinalZoneId();
    uint32 count = 0;
    auto const& sessions = sWorldSessionMgr->GetAllSessions();
    for (auto const& [key, session] : sessions)
    {
        Player* player = session->GetPlayer();
        if (!player || !player->IsAlive() || IsDeadSpectator(player->GetGUID()))
            continue;
        if (player->GetZoneId() == finalZone)
            ++count;
    }
    return count;
}

ObjectGuid BattleRoyalePlayerManager::GetPlayerInFinalZone()
{
    uint32 finalZone = sBRZone->GetFinalZoneId();
    auto const& sessions = sWorldSessionMgr->GetAllSessions();
    for (auto const& [key, session] : sessions)
    {
        Player* player = session->GetPlayer();
        if (!player || !player->IsAlive() || IsDeadSpectator(player->GetGUID()))
            continue;
        if (player->GetZoneId() == finalZone)
            return player->GetGUID();
    }
    return ObjectGuid::Empty;
}

void BattleRoyalePlayerManager::KillAllInFinalZone()
{
    uint32 finalZone = sBRZone->GetFinalZoneId();
    auto const& sessions = sWorldSessionMgr->GetAllSessions();
    for (auto const& [key, session] : sessions)
    {
        Player* player = session->GetPlayer();
        if (!player || !player->IsAlive() || IsDeadSpectator(player->GetGUID()))
            continue;
        if (player->GetZoneId() == finalZone)
        {
            Unit::Kill(player, player);
            OnPlayerDeath(player);
        }
    }
}
void BattleRoyalePlayerManager::HandleWinner(ObjectGuid guid)
{
    if (!guid)
        return;

    Player* winner = ObjectAccessor::FindPlayer(guid);
    if (!winner)
        return;

    auto& state = _playerStates[guid];
    state.isWinner = true;
    state.victoryCount++;
    state.isDead = false;
    _deadSpectators.erase(guid);

    SaveVictoryCount(winner);
    ApplyVictoryBuff(winner, state.victoryCount);

    winner->TeleportTo(POS_ORGRIMMAR.mapId,
                       POS_ORGRIMMAR.x, POS_ORGRIMMAR.y,
                       POS_ORGRIMMAR.z, POS_ORGRIMMAR.o);

    winner->SendSystemMessage("|cffFFD700You are the Mak'gora Champion!|r");

}

void BattleRoyalePlayerManager::StripPlayerGear(Player* player)
{
    // Strip equipped items
    for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        if (player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
            player->DestroyItem(INVENTORY_SLOT_BAG_0, slot, true);

    // Strip backpack
    for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        if (player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
            player->DestroyItem(INVENTORY_SLOT_BAG_0, slot, true);

    // Strip bag contents (keep the bags)
    for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
    {
        Bag* pBag = player->GetBagByPos(bag);
        if (!pBag) continue;
        for (uint32 slot = 0; slot < pBag->GetBagSize(); ++slot)
        {
            Item* item = pBag->GetItemByPos(slot);
            if (item && item->GetTemplate()->InventoryType != INVTYPE_BAG)
                player->DestroyItem(bag, slot, true);
        }
    }

    player->SetMoney(0);
}

void BattleRoyalePlayerManager::ResetPlayerGear(Player* player)
{
    StripPlayerGear(player);
}

void BattleRoyalePlayerManager::TeleportToFactionCapital(Player* player)
{
    if (!player)
        return;
    if (player->GetTeamId() == TEAM_HORDE)
        player->TeleportTo(POS_ORGRIMMAR.mapId,
                           POS_ORGRIMMAR.x, POS_ORGRIMMAR.y,
                           POS_ORGRIMMAR.z, POS_ORGRIMMAR.o);
    else
        player->TeleportTo(POS_STORMWIND.mapId,
                           POS_STORMWIND.x, POS_STORMWIND.y,
                           POS_STORMWIND.z, POS_STORMWIND.o);
}

void BattleRoyalePlayerManager::ApplyVictoryBuff(Player* player, uint32 count)
{
    std::string msg = "|cffFFD700[Mak'gora]|r " + player->GetName() +
                      " now has " + std::to_string(count) + " Mak'gora win(s)!";
    sBRGame->BroadcastMessage(msg);
}

void BattleRoyalePlayerManager::LoadVictoryCount(Player* player)
{
    if (!player)
        return;
    QueryResult result = CharacterDatabase.Query(
        "SELECT wins FROM custom_br_victories WHERE guid = {}",
        player->GetGUID().GetCounter());
    if (result)
        _playerStates[player->GetGUID()].victoryCount = result->Fetch()[0].Get<uint32>();
}

void BattleRoyalePlayerManager::SaveVictoryCount(Player* player)
{
    if (!player)
        return;
    uint32 wins = _playerStates[player->GetGUID()].victoryCount;
    CharacterDatabase.Execute(
        "INSERT INTO custom_br_victories (guid, wins) VALUES ({}, {}) "
        "ON DUPLICATE KEY UPDATE wins = {}",
        player->GetGUID().GetCounter(), wins, wins);
}

bool BattleRoyalePlayerManager::IsDeadSpectator(ObjectGuid guid) const
{
    return _deadSpectators.count(guid) > 0;
}

void BattleRoyalePlayerManager::SetGhostState(Player* player)
{
    if (player)
        player->SendSystemMessage("|cffAAAAAYou are a spectral observer. You may not return to life this round.|r");
}
