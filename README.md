# mod-makgora

A fully featured Battle Royale game mode for [AzerothCore](https://www.azerothcore.org/) (WotLK 3.3.5a).

Players fight to be the last survivor across the zones of Kalimdor and Eastern Kingdoms, with an ever-shrinking safe area, permanent death, and a completely overhauled loot system.

---

## Features

### Core Gameplay
- **Battle Royale game loop** — rounds cycle automatically: Intermission → Grace Period → Zone Elimination → Endgame → repeat
- **Permanent death** — death is final for the round. Dead players become ghosts and spectate
- **Zone elimination** — every round interval, a percentage of zones are consumed by corruption and become deadly
- **Secret final zone** — randomly selected each round, revealed only when endgame begins
- **Continent hint** — at round start, players are told whether the final zone is in Eastern Kingdoms or Kalimdor
- **Grace period** — each round starts with a full interval of safe time before the first zones fall
- **Endgame timer** — when only the final zone remains, a countdown begins. Last player standing wins
- **Sudden death** — if multiple players remain when the timer expires, a 10-minute sudden death overtime begins
- **Thematic sounds** — PvP battle sounds play at round start, victory, and defeat

### Zone System
- **43 vanilla EK/Kalimdor zones** in rotation (no dungeons, raids, or battlegrounds)
- **Black rain weather** visually marks consumed zones
- **2% damage per second** for players in consumed zones, with escalating health-based warnings
- **No damage while on taxi flights** — flying through a consumed zone is safe
- **Corruption warnings** — zone list is announced before each wave, giving players time to flee

### Character Setup
- All new characters start at **level 60**
- All **class spells and abilities** learned automatically
- All **weapon skills** maxed to 300 (class-appropriate only)
- All **EK and Kalimdor flight paths** unlocked
- **Free taxi flights** for all players
- **4x Large Knapsack** (14-slot bags) given on creation
- **Epic mount** provided
- Characters spawn in their **faction capital** (Orgrimmar/Stormwind)
- **Death Knights disabled**

### Loot System
- **Every mob** drops 1–3 random items from the entire vanilla item pool (up to item ID 24000)
- **Weighted rarity** — common items drop frequently, epics and legendaries are rare but possible
- **Corrupted Ashbringer** and other legendary items can drop from any mob
- Junk, placeholder, deprecated, PvP template, and test items are filtered out
- **Player corpses are lootable** — kill players and take their gear
- **No gold drops** — gear is the only currency

### Economy
- **Completely goldless** — no gold drops from any source
- **Free vendors** — arrows, reagents, food, water all available at no cost
- **No durability loss**
- **No soulbinding** — all items are freely tradeable
- **No Auction House**
- **No mail system** — prevents muling
- **Trading enabled** — the only player economy

### Restrictions
- **No parties or raids** — pure every-man-for-himself
- **No battlegrounds or instances**
- **No hearthstone on creation** — must be earned from an innkeeper
- **FFA PvP** everywhere except the 6 capital cities
- **Capital cities are neutral** — safe zones during active rounds
- **Intermission lockdown** — players cannot leave capitals between rounds, flight masters grounded

### Intermission
- Players are teleported back to their faction capital
- Talent points can be assigned freely
- Flight masters are disabled
- All zones are depopulated and respawn when the next round begins

### Win Condition
- Last player alive in the final zone wins
- Winner receives a **victory announcement** to the whole server
- Victory count tracked per character — displayed on each win
- Winner is **teleported to Orgrimmar**
- Winners and capital survivors **keep their gear** into the next round
- Dead players start fresh next round

---

## Installation

### Requirements
- AzerothCore WotLK 3.3.5a (latest master branch)
- MariaDB or MySQL
- A compiled AzerothCore server

### 1. Clone into your modules directory

```bash
cd ~/azerothcore-wotlk/modules/
git clone https://github.com/yourusername/mod-makgora.git
```

### 2. Run the SQL migration

```bash
mysql -u acore -p acore_characters < \
  modules/mod-makgora/sql/characters_br_tables.sql
```

### 3. Copy and configure

```bash
cp modules/mod-makgora/conf/mod-makgora.conf.dist \
   ~/azeroth-server/etc/modules/mod-makgora.conf
```

Edit the conf file to your preference.

### 4. Rebuild AzerothCore

```bash
cd ~/azerothcore-wotlk/build
make -j$(nproc) && make install
```

### 5. Required worldserver.conf settings

Add these to your `worldserver.conf`:

```ini
# FFA PvP
FFAPvPTimer = 0

# Player corpse looting
Death.Corpse.PlayerLoot = 1

# No XP gain (everyone starts at 60)
Rate.XP.Kill    = 0
Rate.XP.Quest   = 0
Rate.XP.Explore = 0

# Starting gold (50g — for flight paths)
StartPlayerMoney = 500000

# Disable Death Knights
CharacterCreating.Disabled.ClassMask = 128
```

---

## Configuration

All settings are in `mod-makgora.conf`:

| Setting | Default | Description |
|---|---|---|
| `BattleRoyale.RoundIntervalMinutes` | 20 | Time between zone wipes |
| `BattleRoyale.IntermissionMinutes` | 15 | Time between rounds |
| `BattleRoyale.ZoneWipePercent` | 50 | % of zones wiped each interval |
| `BattleRoyale.StartingLevel` | 60 | Character level on creation |
| `BattleRoyale.MaxItemId` | 24000 | Max item ID for loot pool (vanilla cap) |
| `BattleRoyale.LootMinItems` | 1 | Min items per mob kill |
| `BattleRoyale.LootMaxItems` | 3 | Max items per mob kill |
| `BattleRoyale.LootRarityBias` | 10 | Higher = common items more likely |
| `BattleRoyale.PlayerLootBagPercent` | 50 | % of bag items dropped on player death |

---

## Game Design Notes

### The Three Archetypes
The mode naturally produces three distinct playstyles:

- **The Rat** — farms mobs, avoids combat, flees to safe zones, never goes for the win, stacks gear across rounds (gear kept if alive in capital at round end)
- **The Champion** — wins, keeps gear, flies in late with full kit to defend their streak
- **The Berserker** — goes for the win every round, dies frequently, always starts fresh

### Gear Persistence
- **Winners** keep all gear into the next round
- **Players alive in a capital** at round end keep all gear
- **Dead players** start completely fresh — all gear lost
- This creates a natural risk/reward: farming gear is valuable but dying loses everything

### The Economy
With no gold and no Auction House, trading is the only market. Every trade is a direct barter, every death is a total loss. This makes gear the only currency and every interaction meaningful.

---

## Known Issues / Work in Progress

- Victory buff is currently a world announcement only — a proper visual aura is planned
- Zone names display as "Zone XXXXX" — DBC zone name data needs to be loaded
- Respawn timers restore to a flat 300s rather than original values
- Sudden death and player corpse looting require two players to test fully

---

## Architecture

```
BattleRoyaleGameManager   — State machine (Intermission → Active → Endgame)
BattleRoyaleZoneManager   — Zone list, burnt zones, wipe execution, weather
BattleRoyalePlayerManager — Character setup, death/ghost, lockdown, gear
BattleRoyaleLootManager   — Item pool, weighted random drops, corpse loot
BattleRoyaleScripts       — All AzerothCore hook registrations
BattleRoyaleLoader        — Module entry point
```

---

## Credits

Built with [AzerothCore](https://www.azerothcore.org/).

Vibecoded in a weekend using Claude Sonnet 4.6.

Inspired by the Mak'gora — the Orcish tradition of honorable single combat to the death.

---

## License

GPL-2.0 — see [LICENSE](LICENSE)

No supoprt is/will be provided for this code. Talk to your favorite LLM if you need support. Please fork/use it as you see fit.
