#include "BattleRoyaleGameManager.h"
#include "BattleRoyaleZoneManager.h"
#include "BattleRoyalePlayerManager.h"
#include "BattleRoyaleLootManager.h"

#include "ScriptMgr.h"
#include "Player.h"
#include "Creature.h"
#include "Item.h"
#include "Group.h"
#include "Mail.h"
#include "AuctionHouseMgr.h"
#include "SpellInfo.h"
#include "LootMgr.h"
#include "Map.h"
#include "WorldSession.h"
#include "UnitScript.h"
#include "WorldSessionMgr.h"
#include "Chat.h"
#include "DatabaseEnv.h"

// ============================================================
// World Script
// ============================================================
class BRWorldScript : public WorldScript
{
public:
    BRWorldScript() : WorldScript("BRWorldScript") {}

    void OnStartup() override
    {
        sBRGame->Initialize();
        sBRZone->Initialize();
        sBRPlayer->Initialize();
        sBRLoot->Initialize();

        CharacterDatabase.Execute(
            "CREATE TABLE IF NOT EXISTS custom_br_victories ("
            "  guid INT UNSIGNED NOT NULL PRIMARY KEY,"
            "  wins INT UNSIGNED NOT NULL DEFAULT 0"
            ")");
    }

    void OnUpdate(uint32 diff) override
    {
        sBRGame->Update(diff);
    }
};

// ============================================================
// Player Script
// ============================================================
class BRPlayerScript : public PlayerScript
{
public:
    BRPlayerScript() : PlayerScript("BRPlayerScript") {}

    // Character creation — set up stats, skills, bags
    // DK blocking: we handle via OnPlayerCreate since CanCreateCharacter doesn't exist
    void OnPlayerFirstLogin(Player* player) override
    {
        if (sBRGame->AreDKsDisabled() && player->getClass() == CLASS_DEATH_KNIGHT)
        {
            // Mark for deletion — can't safely delete here but we prevent setup
            player->SendSystemMessage("|cffFF0000Death Knights are disabled in Battle Royale.|r");
            // Kick them back to char select by closing session
            if (player->GetSession())
                player->GetSession()->KickPlayer("Death Knights disabled");
            return;
        }
        sBRPlayer->SetupNewCharacter(player);
    }

    void OnPlayerLogin(Player* player) override
    {
        sBRPlayer->OnPlayerLogin(player);
    }

    // Permanent death hooks
    void OnPlayerKilledByCreature(Creature* /*killer*/, Player* victim) override
    {
        sBRPlayer->OnPlayerDeath(victim);
    }

    void OnPlayerPVPKill(Player* /*killer*/, Player* victim) override
    {
        sBRPlayer->OnPlayerDeath(victim);
    }

    // Block resurrection
    bool OnPlayerCanResurrect(Player* player) override
    {
        return sBRPlayer->CanResurrect(player);
    }

    // Prevent ghost players from resurrecting via spirit healer
    void OnPlayerResurrect(Player* player, float /*restore_percent*/, bool& applySickness) override
    {
        if (!sBRPlayer->CanResurrect(player))
        {
            // Re-kill them — keep them as ghost
            applySickness = false;
            player->KillPlayer();
        }
    }

    // Zone change — intermission lockdown + burnt zone fatigue
    void OnPlayerUpdateZone(Player* player, uint32 newZone, uint32 /*newArea*/) override
    {
        sBRPlayer->OnPlayerZoneChange(player, newZone);
    }

    // Per-tick — fatigue in burnt zones
    void OnPlayerUpdate(Player* player, uint32 diff) override
    {
        sBRPlayer->OnPlayerUpdate(player, diff);
    }

    // Strip soulbinding on item equip/store
    void OnPlayerAfterMoveItemFromInventory(Player* /*player*/, Item* item,
                                            uint8 /*bag*/, uint8 /*slot*/, bool /*update*/) override
    {
        if (sBRGame->IsSoulbindingDisabled() && item)
            BattleRoyaleLootManager::StripSoulbind(item);
    }

    // Block party invites
    bool OnPlayerCanGroupInvite(Player* player, std::string& /*membername*/) override
    {
        if (sBRGame->ArePartiesDisabled())
        {
            player->SendSystemMessage("|cffFFFF00Party formation is disabled in Battle Royale.|r");
            return false;
        }
        return true;
    }

    // Intermission PvP block + capital city safety
    void OnPlayerIsFFAPvP(Player* player, bool& result) override
    {
        if (sBRGame->IsIntermission())
            result = false;
        else if (sBRZone->IsCapitalZone(player->GetZoneId()))
            result = false;
    }

    void OnPlayerIsPvP(Player* player, bool& result) override
    {
        if (sBRGame->IsIntermission())
            result = false;
        else if (sBRZone->IsCapitalZone(player->GetZoneId()))
            result = false;
    }

    bool OnPlayerCanJoinInBattlegroundQueue(Player* player, ObjectGuid /*BattlemasterGuid*/,
        BattlegroundTypeId /*BGTypeID*/, uint8 /*joinAsGroup*/,
        GroupJoinBattlegroundResult& /*err*/) override
    {
        if (sBRGame->AreBGsDisabled())
        {
            player->SendSystemMessage("|cffFFFF00Battlegrounds are disabled in Battle Royale.|r");
            return false;
        }
        return true;
    }

    void OnPlayerMoneyChanged(Player* player, int32& amount) override
    {
        // Prevent gold from going below 0 — makes taxi flights effectively free
        if (amount < 0 && player->GetMoney() == 0)
            amount = 0;
    }
};

// ============================================================
// Creature Script — burnt zone spawn kills
// ============================================================
class BRAllCreatureScript : public AllCreatureScript
{
public:
    BRAllCreatureScript() : AllCreatureScript("BRAllCreatureScript") {}

    void OnCreatureAddWorld(Creature* creature) override
    {
        if (!sBRGame->IsActive() && !sBRGame->IsEndgame())
            return;
        sBRZone->HandleCreatureSpawnInBurntZone(creature);
    }
};

// ============================================================
// Loot Script — inject random items
// ============================================================

// ============================================================
// Mail Script — disable mail
// ============================================================
class BRMailScript : public MailScript
{
public:
    BRMailScript() : MailScript("BRMailScript") {}

    void OnBeforeMailDraftSendMailTo(MailDraft* /*mailDraft*/, MailReceiver const& /*receiver*/,
        MailSender const& /*sender*/, MailCheckMask& /*checked*/, uint32& /*deliver_delay*/,
        uint32& /*custom_expiration*/, bool& /*deleteMailItemsFromDB*/, bool& sendMail) override
    {
        if (sBRGame->IsMailDisabled())
            sendMail = false;
    }
};

// ============================================================
// Auction House Script — disable AH
// ============================================================

// ============================================================
// Map Script — block instance entry
// ============================================================
class BRAllMapScript : public AllMapScript
{
public:
    BRAllMapScript() : AllMapScript("BRAllMapScript") {}

    void OnPlayerEnterAll(Map* map, Player* player) override
    {
        if (!sBRGame->AreInstancesDisabled())
            return;
        if (map->GetInstanceId() != 0)
        {
            player->SendSystemMessage("|cffFFFF00Dungeons and raids are disabled in Battle Royale.|r");
            sBRPlayer->TeleportToFactionCapital(player);
        }
    }
};

// ============================================================
// Battleground Script — disable BGs
// ============================================================

// ============================================================
// Gossip Script — block flight masters during intermission
// ============================================================
class BRCreatureScript : public CreatureScript
{
public:
    BRCreatureScript() : CreatureScript("BRCreatureScript") {}

    bool OnGossipHello(Player* player, Creature* creature) override
    {
        if (!creature->IsTaxi())
            return false;

        if (sBRGame->IsIntermission())
        {
            player->SendSystemMessage("|cffFFFF00Flight masters are grounded during intermission.|r");
            return true;
        }
        return false;
    }
};

// ============================================================
// Item Script — strip soulbinding on create
// ============================================================
// ============================================================
// Misc Script — loot injection, soulbind, AH block
// ============================================================
class BRMiscScript : public MiscScript
{
public:
    BRMiscScript() : MiscScript("BRMiscScript") {}

    bool CanApplySoulboundFlag(Item* /*item*/, ItemTemplate const* /*proto*/) override
    {
        if (sBRGame->IsSoulbindingDisabled())
            return false;
        return true;
    }

    bool CanSendAuctionHello(WorldSession const* /*session*/, ObjectGuid /*guid*/, Creature* /*creature*/) override
    {
        if (sBRGame->IsAHDisabled())
            return false;
        return true;
    }
};
// ============================================================
// Unit Script — inject loot into all creature deaths
// ============================================================
class BRUnitScript : public UnitScript
{
public:
    BRUnitScript() : UnitScript("BRUnitScript") {}

    void OnUnitDeath(Unit* unit, Unit* killer) override
    {
        if (!sBRGame->IsActive() && !sBRGame->IsEndgame())
            return;

        Creature* creature = unit->ToCreature();
        if (!creature)
            return;

        if (creature->IsPet() || creature->IsTotem())
            return;
        if (!killer || !killer->ToPlayer())
            return;

        // Inject random loot directly into creature loot object
        LOG_INFO("module", "BattleRoyale: Injecting loot into creature {}.", creature->GetEntry());
        sBRLoot->InjectRandomLoot(&creature->loot,
            sBRGame->GetLootMinItems(),
            sBRGame->GetLootMaxItems());
    }
};


// ============================================================
// Registration
// ============================================================
void AddSC_BattleRoyale()
{
    new BRWorldScript();
    new BRPlayerScript();
    new BRAllCreatureScript();
    new BRMailScript();
    new BRAllMapScript();
    new BRCreatureScript();
    new BRMiscScript();
    new BRUnitScript();
}
