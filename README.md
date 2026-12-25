# Bot Level Brackets for Turtle WoW (Native-Task Population Orchestrator)

![Bot Level Brackets Banner](preview.jpg)

[![Turtle WoW](https://img.shields.io/badge/Turtle_WoW-1.18.1%20%2F%201.12.1-orange.svg)](https://turtle-wow.org)
[![Core](https://img.shields.io/badge/Core-tortoise--wow%20(vMaNGOS)-blue.svg)](https://github.com/tortoise-wow/tortoise-wow)
[![Bot Engine](https://img.shields.io/badge/Bot%20Engine-TortoiseBots%20%7C%20PlayerBots-brightgreen.svg)](https://github.com/Sagiroth/TortoiseBots)
[![Architecture](https://img.shields.io/badge/Architecture-Native--Task%20Orchestrator-purple.svg)]()
[![Platform](https://img.shields.io/badge/Platform-Windows%20%7C%20Linux-lightgrey.svg)]()
[![License](https://img.shields.io/badge/License-GPL--2.0--or--later-blue.svg)](LICENSE)

An intelligent, non-intrusive population orchestrator engineered for **Turtle WoW custom vMaNGOS (`tortoise-wow`)** and the **`TortoiseBots`** companion AI engine.

The module monitors bot population distribution, identifies capital city and outdoor deficits, filters eligible bots, and requests **already implemented native tasks** through verified public entry points (`CityVisitService::RequestVisit` and `PlayerbotAI::DoSpecificAction`). The native bot engine owns 100% of gameplay execution, combat, pathfinding, and movement. Both the core server and bot engines remain completely untouched.

---

## 🌟 Key Features & Architectural Invariants

```mermaid
flowchart TD
    subgraph mod_twow_bot_level_brackets["mod-twow-bot-level-brackets (Population Orchestrator)"]
        Census["Census Manager<br/>(Physical Residents, Inbound, Pending)"]
        Policy["Population Policy & Quotas<br/>(Largest-Remainder Apportionment)"]
        Protections["Social Protection Cache<br/>(Player Groups, Friends, Guilds)"]
        Coordinator["Coordinator Scheduling Loop<br/>(Round-Robin Cursor, No Starvation)"]
        Ledger["Request Ledger<br/>(1-Task-per-Bot Deduplication Barrier)"]
        Diagnostics["Diagnostic Manager<br/>(2000-Event Ring Buffer, Rate Limiter)"]
        Adapter["Native Task Adapter<br/>(Public Native Request Dispatch)"]

        Census --> Policy
        Policy --> Coordinator
        Protections --> Coordinator
        Ledger <--> Coordinator
        Coordinator --> Diagnostics
        Coordinator --> Adapter
    end

    subgraph NativeEngines["Unchanged Engine Space (The Unediting Doctrine)"]
        CityService["TortoiseBots CityVisitService::RequestVisit<br/>(Native Lease Arbitration & Dwell)"]
        BotAction["PlayerbotAI::DoSpecificAction<br/>(action->isUseful & action->isPossible)"]
        CoreWorld["tortoise-wow Core Engine<br/>(Pristine & Read-Only)"]
    end

    Adapter -->|City Visits| CityService
    Adapter -->|Outdoor Activities| BotAction
    CityService -.-> CoreWorld
    BotAction -.-> CoreWorld
```

1. **Brackets Orchestrates; Unchanged Playerbots Executes:**
   The module never injects custom strategies, actions, triggers, or values (`RegisterAiContextAugmenter` is deliberately avoided). It queries existing native services to determine where bots are needed and requests genuine existing tasks.
2. **Strict Immutability (The Unediting Doctrine):**
   `tortoise-wow` (core) and `TortoiseBots` (bot engine) are 100% read-only. All scheduling, telemetry, state tracking, and commands reside exclusively within standalone module space.
3. **Active Level Redistribution & Full Native Provisioning:**
   Maintains healthy population distribution across 7 level brackets (1-9, 10-19, 20-29, 30-39, 40-49, 50-59, 60). Leveled bots receive complete `TortoiseBots` provisioning: spells, talents, defense/weapon skills, Plate/Mail at 40, Riding 75/150, racial mounts, primary & secondary professions with tools, and autogear. Teleport on level adjustment is enabled by default (`BotLevelBrackets.TeleportOnLevelChange = 1`) to route bots to authentic multi-village destination pools mapped directly from the official **Turtle WoW Zone Level Chart**.
4. **Multi-Village Network & Faction-Segregated Contested Hubs:**
   Destination pools include canonical towns, villages, and outposts (e.g. Westfall: Sentinel Hill, Saldean's Farm, Moonbrook; Loch Modan: Thelsamar, Farstrider Lodge; Silverpine: Sepulcher, Pyrewood; Ashenvale: Astranaar vs Splintertree/Zoram'gar; Hillsbrad: Southshore vs Tarren Mill; Balor, Gilneas, Lapidis, Gillijim, Tel'Abim, Hyjal). Contested (`B`) zones strictly separate Alliance and Horde landing outposts.
5. **High-Resiliency Teleportation Engine:**
   - **Asynchronous In-Combat Queue (`s_pendingTeleports`)**: Bots engaged in combat, on flight paths, or in battlegrounds are never interrupted or dropped; requests are deferred with a 60-second TTL until the bot safely exits combat.
   - **Anti-Ping-Pong Backoff**: Rejection cooldown prevents rapid thrashing between city errands and outdoor leveling zones.
   - **Rolling Window Hourly Throttle**: Protects the server against mass-relocation lag spikes during server boots or large rebalancing passes.
   - **Terrain Floor Sampling & Anti-Fall Engine (`mod-twow-arrival-floor`)**: Validates VMap/MMap ground geometry (`SampleFloorHeight`) and anchors arriving bots for 5 seconds to eliminate world geometry fall-through glitches.
   - **Bot AI Realignment**: Clears stale `TravelTarget` instances in `sTravelMgr`, resets strategies from `-rpg` to `+travel,+grind`, and dispatches `choose travel target` to orient the bot immediately.
6. **Automated Starter & Wrong-Map Dispersal:**
   Background checks automatically evacuate over-leveled bots (> Level 9) from the 8 starter valleys and return stranded bots from invalid expansion maps back to the open world.
7. **Native Need & Feasibility Gates Preserved:**
   Every dispatched action flows through `PlayerbotAI::DoSpecificAction`, which evaluates `action->isUseful()` and `action->isPossible()` before execution. If a bot cannot perform an action, the native engine refuses it safely.
8. **Transient 1-Task-per-Bot Deduplication Barrier:**
   The `RequestLedger` ensures bots never receive duplicate or competing task requests while an existing request is pending or executing, backed by exponential backoff on native rejections.
9. **Round-Robin Anti-Starvation Scheduling:**
   A rotating cursor eliminates first-GUID bias, guaranteeing that candidate bots are evaluated fairly across the entire online population.
10. **8 Racial Capital City Hubs:**
   Full support for classic and custom Turtle WoW racial capitals with canonical `.teleport <city>` entry coordinates:
   - **Alliance:** Stormwind, Ironforge, Darnassus, and Alah'Thalas (High Elf capital).
   - **Horde:** Orgrimmar, Undercity, Thunder Bluff, and Sparkwater Port (Goblin capital).
11. **42 Audited Native Activities:**
   Typed capability registry with individual configuration toggles for quest turn-ins, grinding, exploration, vendor visits, auction house, repairs, training, and gathering.
12. **Multi-Tier Social Safeguards:**
   Protects bots grouped with real players, on human friend lists, in human guilds (online or offline), or named in `ExcludedNames`.
13. **Comprehensive Administration & Telemetry:**
   Full in-game `.blb` command suite with a real-time diagnostic decision engine (`.blb explain <guid>`), 2000-event circular ring buffer, token-bucket rate limiter, and dry-run execution mode.

---

## 🏛️ Modular Subsystem Architecture

The codebase is organized into cleanly decoupled subsystems in `src/`:

| Subsystem | Source Location | Responsibility |
|:---|:---|:---|
| **`compat/`** | [`src/compat/NativeTaskAdapter.h`](src/compat/NativeTaskAdapter.h) | Thin abstraction layer dispatching requests to `CityVisitService` and `PlayerbotAI`. |
| **`policy/`** | [`src/policy/PopulationPolicy.h`](src/policy/PopulationPolicy.h)<br/>[`src/policy/QuotaAllocator.h`](src/policy/QuotaAllocator.h) | Configuration schema, target math, largest-remainder apportionment, and bounds clamping. |
| **`world/`** | [`src/world/ReadOnlyCatalog.h`](src/world/ReadOnlyCatalog.h)<br/>[`src/world/Census.h`](src/world/Census.h) | Hub catalog, outdoor zone definitions, and coherent point-in-time census snapshots. |
| **`scheduling/`** | [`src/scheduling/Coordinator.h`](src/scheduling/Coordinator.h)<br/>[`src/scheduling/RequestLedger.h`](src/scheduling/RequestLedger.h) | Periodic scheduling pass, cursor rotation, task deduplication, and rejection backoff. |
| **`distribution/`** | [`src/distribution/LevelDistributionManager.h`](src/distribution/LevelDistributionManager.h) | Autonomous level bracket redistribution, RAM-first pending queue, starting-zone and wrong-map dispersals. |
| **`activities/`** | [`src/activities/ActivityRegistry.h`](src/activities/ActivityRegistry.h) | Catalog of 42 audited native activities mapped to capability domains. |
| **`social/`** | [`src/social/ProtectionCache.h`](src/social/ProtectionCache.h) | Caches protecting bots interacting with real players or human guilds. |
| **`commands/`** | [`src/commands/BotBracketsCommands.h`](src/commands/BotBracketsCommands.h) | Implementation of all `.blb` GM and operator console commands. |
| **`debug/`** | [`src/debug/DiagnosticManager.h`](src/debug/DiagnosticManager.h) | Telemetry ring buffer, rate limiting, logging categories, and dry-run simulation. |

---

## 📋 Audited Native Activities Catalog

All 42 native bot activities are classified by capability domain:

| Domain | Description | Example Activities |
|:---|:---|:---|
| `RequestableExact` | Native engine accepts explicit destination/target request. | `CityVisit`, `TravelToZone`, `FollowPath` |
| `RequestableNativeChoice` | Module requests task type; native engine selects specific target/vendor. | `Grind`, `TurnInQuest`, `Repair`, `SellVendor`, `TrainClass` |
| `LocalOnly` | Action only executed when bot is already co-located with NPC/object. | `AuctionBid`, `AuctionPost`, `BuyReagents`, `OpenMailbox` |
| `ObserveOnly` | Module monitors behavior but never issues synthetic requests. | `LevelProgression`, `PvpQueue`, `DungeonGrouping` |
| `Unavailable` | Not exposed as a safe public request in unchanged native engine. | `ForcedTeleport`, `InstantLevelReset`, `DirectStrategyInject` |

---

## 🛠️ Installation & Build Setup

From the TortoiseWoW source root, clone or copy the module directly into `modules/mod-twow-bot-level-brackets/`. For PlayerBot integration, place [TortoiseBots](https://github.com/tortoise-wow-stack/TortoiseBots) in `modules/TortoiseBots` and add `-DMODULE_TORTOISEBOTS=static` to the configure command.

```bash
git clone https://github.com/Ildourol/mod-twow-bot-level-brackets.git modules/mod-twow-bot-level-brackets
```

**Linux**

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DMODULE_MOD_TWOW_BOT_LEVEL_BRACKETS=static
cmake --build build --parallel
```

**Windows** (PowerShell, Visual Studio 2022 with C++ tools)

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DMODULE_MOD_TWOW_BOT_LEVEL_BRACKETS=static
cmake --build build --config Release --parallel
```

Preserve the CMake options for your existing server and modules. Deploy the rebuilt `mangosd` (`mangosd.exe` on Windows). Copy the module’s `conf/mod_twow_bot_level_brackets.conf.dist` to `modules/mod_twow_bot_level_brackets.conf` beside the active `mangosd.conf` and restart after completing any setup below.

**Database.** No manual import is needed when `Database.AutoUpdate.Enabled = 1`, `Database.AutoUpdate.AllowedModules` is `all` or includes `mod-twow-bot-level-brackets`, and the server can read the module’s SQL at the source path used by the build. With the standard database folder names, the core applies `data/sql/character/` at startup. Keep `Database.AutoUpdate.SortByName = 1` and check the startup log. For a manual install, back up the affected databases, apply the files in filename order to the matching databases, and exclude this module from the updater.

Run `.blb status` after startup to verify the active bot engine.

## ⚙️ Configuration Reference

Key configuration parameters in `mod_twow_bot_level_brackets.conf`:

```ini
[BotLevelBrackets]
# Master enable switch
BotLevelBrackets.Enabled = 1

# Level Distribution & Rebalancing
BotLevelBrackets.LevelDistribution.Enabled = 1
BotLevelBrackets.LevelDistribution.CheckFrequency = 300
BotLevelBrackets.TeleportOnLevelChange = 1
BotLevelBrackets.StartingZoneDisperse.Enabled = 1
BotLevelBrackets.WrongMapDisperse.Enabled = 1

# Level Bracket Percentages (Must sum to 100%)
# Alliance Brackets 1-7 (1-9, 10-19, 20-29, 30-39, 40-49, 50-59, 60):
BotLevelBrackets.Alliance.Range1.Pct = 16
BotLevelBrackets.Alliance.Range2.Pct = 14
BotLevelBrackets.Alliance.Range3.Pct = 14
BotLevelBrackets.Alliance.Range4.Pct = 14
BotLevelBrackets.Alliance.Range5.Pct = 14
BotLevelBrackets.Alliance.Range6.Pct = 14
BotLevelBrackets.Alliance.Range7.Pct = 14

# Horde Brackets 1-7 (1-9, 10-19, 20-29, 30-39, 40-49, 50-59, 60):
BotLevelBrackets.Horde.Range1.Pct = 16
BotLevelBrackets.Horde.Range2.Pct = 14
BotLevelBrackets.Horde.Range3.Pct = 14
BotLevelBrackets.Horde.Range4.Pct = 14
BotLevelBrackets.Horde.Range5.Pct = 14
BotLevelBrackets.Horde.Range6.Pct = 14
BotLevelBrackets.Horde.Range7.Pct = 14

# City Orchestration
BotLevelBrackets.City.Enabled = 1
BotLevelBrackets.City.TransitMode = 2
BotLevelBrackets.City.MaxBotsPerCity = 60
BotLevelBrackets.City.PickAllBrackets = 1
BotLevelBrackets.City.MinLevel = 1
BotLevelBrackets.City.DwellDurationMs = 300000

# Capital Targets (% of faction bots: 30% total across capitals, 70% outdoors)
BotLevelBrackets.City.StormwindTarget = 10
BotLevelBrackets.City.IronforgeTarget = 8
BotLevelBrackets.City.DarnassusTarget = 6
BotLevelBrackets.City.AlahThalasTarget = 6

BotLevelBrackets.City.OrgrimmarTarget = 10
BotLevelBrackets.City.UndercityTarget = 8
BotLevelBrackets.City.ThunderBluffTarget = 6
BotLevelBrackets.City.SparkwaterTarget = 6

# Outdoor World Distribution & Field Reserve (1 = enabled, outdoor bots follow 100% native TortoiseBots AI)
BotLevelBrackets.World.Enabled = 1
BotLevelBrackets.World.FieldReservePct = 70

# Social & Identity Protections
BotLevelBrackets.Protection.IgnoreFriendListed = 1
BotLevelBrackets.Protection.IgnoreRealPlayerGuilds = 1
BotLevelBrackets.Protection.IgnoreArenaTeams = 1
BotLevelBrackets.Protection.ExcludedBotNames = ""

# Activity Registry & Diagnostics
BotLevelBrackets.Activities.Enabled = 1
BotLevelBrackets.Debug.Mode = Off
```

---

## 🎮 In-Game Command Reference (`.blb`)

All commands require `SEC_MODERATOR` or `SEC_ADMINISTRATOR` permissions:

| Command | Description |
|:---|:---|
| `.blb status` | Global overview of module state, active engine, census totals, and ledger size. |
| `.blb cities` *(or `.blb hubs`)* | Tabular breakdown of the 8 racial capitals: residents, inbound, pending, and shortfalls. |
| `.blb world` *(or `.blb regions`)* | Outdoor world distribution, active field reserve percentage, and regional catalog. |
| `.blb brackets` | Level bracket distribution across all 7 ranges, desired percentages, and advisory shortages. |
| `.blb activities` | Full catalog of 42 audited native activities, support classes, and enabled states. |
| `.blb ledger` *(or `.blb pending`)* | Inspects pending, submitted, executing, and cooldown task requests in memory. |
| `.blb stats` | Cumulative metrics (coordinator cycles, requests submitted, accepted, rejected, timed out). |
| `.blb explain <guid>` | Real-time diagnostic decision report explaining why a bot was or was not orchestrated. |
| `.blb explain city <0-7>` | Detailed quota breakdown for a specific capital city (effective headcount vs target). |
| `.blb reload` | Safely reloads configuration and refreshes caches without interrupting active native tasks. |
| `.blb force` | Manually triggers an immediate bounded coordinator pass. |
| `.blb cleanup` | Prunes expired ledger entries and resets expired rejection cooldowns. |
| `.blb debug [off\|summary\|trace\|dryrun]` | Adjusts runtime logging verbosity or enables dry-run execution. |

---

## 🧪 Testing & Verification

The module includes an automated validation suite in `tests/`:

```bash
# 1. Verify 42 configuration defaults match the shipped template
python tests/test_config_defaults.py

# 2. Verify quota apportionment math and hysteresis deadbands
python tests/test_hub_population.py

# 3. Run full behavioral test discovery
python -m unittest discover -s tests -v

# 4. Verify module compliance against Turtle vMaNGOS framework
python tools/audit_module_port.py mod-twow-bot-level-brackets

# 5. Verify core and bot engine immutability (The Unediting Doctrine)
powershell -ExecutionPolicy Bypass -File tools/verify_core_immutability.ps1
```

---

## 📚 Documentation Index

- **[`docs/TELEPORT_LOCATIONS_GUIDE.md`](docs/TELEPORT_LOCATIONS_GUIDE.md)** *(and [`TELEPORT_LOCATIONS_GUIDE.md`](TELEPORT_LOCATIONS_GUIDE.md))*: Master directory of teleport destinations, XYZ coordinates for all 7 level brackets (including custom Turtle WoW zones and villages), and comprehensive guide to the teleportation and anti-thrashing engine.
- **[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)**: Deep dive into internal class hierarchy, data flows, and concurrency.
- **[`docs/GUIDE.md`](docs/GUIDE.md)**: Comprehensive operator, configuration, and troubleshooting manual.

---

## 📄 License

This module is released under the **GNU General Public License v2 or later (`GPL-2.0-or-later`)**, matching the licensing of the Turtle WoW custom vMaNGOS core ecosystem. See [LICENSE](LICENSE) for the full text.

## Database Setup (VMaNGOS)

`Database.AutoUpdate.Enabled = 1` in `mangosd.conf` does **not** auto-import this module's SQL files. Import `data/sql/character/*.sql` into your `characters` database manually before starting `mangosd`.
