#include "NativeTaskAdapter.h"
#include "../policy/PopulationPolicy.h"

#if defined(HAVE_TORTOISEBOTS)
#include "Common.h"
#include "Objects/Player.h"
#include "Group/Group.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Maps/Map.h"
#include "Maps/MapManager.h"
#include "Maps/GridMap.h"
#include "Movement/MovementPacketSender.h"
#include "Movement/MotionMaster.h"
#ifndef TORTOISEBOTS_VMANGOS_HOST
#define TORTOISEBOTS_VMANGOS_HOST 1
#endif
#ifndef MANGOSBOT_ZERO
#define MANGOSBOT_ZERO 1
#endif
#ifndef CMANGOS
#define CMANGOS 1
#endif
#include "ai/botpch.h"
#include "runtime/BotActivityLease.h"
#include "runtime/BotManager.h"
#include "runtime/PlayerbotAIStorage.h"
#include "ai/playerbot/RandomBotFacade.h"
#include "ai/playerbot/PlayerbotAI.h"
#include "ai/playerbot/PlayerbotAIConfig.h"
#include "ai/playerbot/PlayerbotFactory.h"
#include "ai/playerbot/TravelMgr.h"
#include "ai/playerbot/strategy/AiObjectContext.h"
#include "ai/playerbot/policy/travel/MountShopPolicy.h"
#include "ai/playerbot/strategy/values/MountValues.h"
#include "runtime/GearItemLevelCapPolicy.h"
#include "runtime/policy/provision/GearBlacklistPolicy.h"
#include "ai/playerbot/RandomItemMgr.h"
#include "Objects/Bag.h"
#elif defined(HAVE_LEGACY_PLAYERBOTS)
#include "Common.h"
#include "Player.h"
#include "Group.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "playerbot/PlayerbotAI.h"
#include "playerbot/PlayerbotFactory.h"
#include "playerbot/RandomPlayerbotMgr.h"
#else
// Generic Headless / Test doubles
#include "Objects/Player.h"
#include "Group/Group.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#endif

#include "Util.h"
#include "Utilities/Random.h"

#include <unordered_map>
#include <mutex>
#include <ctime>
#include <sstream>
#include <algorithm>
#include <deque>

namespace BotLevelBrackets
{

const char* GetTaskAdmissionResultName(TaskAdmissionResult res)
{
    switch (res)
    {
        case TaskAdmissionResult::Accepted:        return "Accepted";
        case TaskAdmissionResult::AlreadyActive:   return "AlreadyActive";
        case TaskAdmissionResult::Busy:            return "Busy";
        case TaskAdmissionResult::Protected:       return "Protected";
        case TaskAdmissionResult::UnsupportedCity: return "UnsupportedCity";
        case TaskAdmissionResult::UnsafeRoute:     return "UnsafeRoute";
        case TaskAdmissionResult::Unavailable:     return "Unavailable";
        case TaskAdmissionResult::BudgetExhausted: return "BudgetExhausted";
        default:                                   return "Failed";
    }
}

EngineKind NativeTaskAdapter::GetEngineKind()
{
#if defined(HAVE_TORTOISEBOTS)
    return EngineKind::TortoiseBots;
#elif defined(HAVE_LEGACY_PLAYERBOTS)
    return EngineKind::LegacyPlayerBots;
#else
    return EngineKind::GenericHeadless;
#endif
}

const char* NativeTaskAdapter::GetEngineName()
{
#if defined(HAVE_TORTOISEBOTS)
    return "TortoiseBots (Native Modular)";
#elif defined(HAVE_LEGACY_PLAYERBOTS)
    return "Legacy PlayerBots";
#else
    return "Generic Headless Session Mode";
#endif
}

bool NativeTaskAdapter::IsBot(Player* player)
{
    if (!player)
        return false;

#if defined(HAVE_TORTOISEBOTS)
    return TortoiseBots::BotManager::Instance().IsBot(player->GetObjectGuid());
#elif defined(HAVE_LEGACY_PLAYERBOTS)
    return sRandomPlayerbotMgr.IsRandomBot(player);
#else
    return player->GetSession() && player->GetSession()->IsHeadless();
#endif
}

bool NativeTaskAdapter::IsRandomBot(Player* player)
{
    if (!player)
        return false;

#if defined(HAVE_TORTOISEBOTS)
    return TortoiseBots::BotManager::Instance().IsRandomBot(player->GetObjectGuid());
#elif defined(HAVE_LEGACY_PLAYERBOTS)
    return sRandomPlayerbotMgr.IsRandomBot(player);
#else
    return IsBot(player);
#endif
}

bool NativeTaskAdapter::IsInRandomAccountList(uint32_t accountId)
{
#if defined(HAVE_TORTOISEBOTS) || defined(HAVE_LEGACY_PLAYERBOTS)
    return sPlayerbotAIConfig.IsInRandomAccountList(accountId);
#else
    (void)accountId;
    return false;
#endif
}

bool NativeTaskAdapter::HasRealPlayerMaster(Player* player)
{
    if (!player)
        return false;

#if defined(HAVE_TORTOISEBOTS)
    PlayerbotAI* ai = PlayerbotAIStorage::Instance().GetAI(player);
    if (ai && ai->HasRealPlayerMaster())
        return true;
    TortoiseBots::BotRecord* rec = TortoiseBots::BotManager::Instance().FindBot(player->GetObjectGuid());
    if (rec && !rec->masterGuid.IsEmpty())
        return true;
    return false;
#elif defined(HAVE_LEGACY_PLAYERBOTS)
    PlayerbotAI* ai = player->GetPlayerbotAI();
    return ai && ai->HasRealPlayerMaster();
#else
    return false;
#endif
}

bool NativeTaskAdapter::HasRealPlayerInParty(Player* player)
{
    if (!player)
        return false;

    Group* group = player->GetGroup();
    if (!group)
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->getSource();
        if (member && member->IsInWorld() && member->GetSession() && !member->GetSession()->IsHeadless())
            return true;
    }
    return false;
}

bool NativeTaskAdapter::IsFreeBot(Player* player)
{
    if (!player || !IsBot(player))
        return false;

    if (HasRealPlayerMaster(player))
        return false;

    if (HasRealPlayerInParty(player))
        return false;

#if defined(HAVE_TORTOISEBOTS)
    return sRandomBotFacade.IsFreeBot(player);
#else
    return true;
#endif
}

bool NativeTaskAdapter::IsInWorldAndReady(Player* player)
{
    if (!player || !player->IsInWorld() || !player->IsAlive())
        return false;

    if (player->IsInCombat() || player->IsBeingTeleported())
        return false;

    if (player->GetMap() && (player->GetMap()->IsDungeon() || player->GetMap()->IsRaid() || player->GetMap()->IsBattleGround()))
        return false;

    return true;
}

struct CityVisitRecord
{
    uint64_t requestId = 0;
    ObjectGuid botGuid;
    CityId cityId = CityId::None;
    uint32_t requestedAt = 0;
    uint32_t arrivedAt = 0;
    uint32_t lastPulseAt = 0;
    uint32_t minDwellDurationMs = 300000;
    uint32_t maxDwellDurationMs = 600000;
    TransitMode transitMode = TransitMode::Travel;
    uint32_t configGeneration = 0;
    enum State : uint8_t { Traveling, Visiting } state = Traveling;
};

static std::unordered_map<ObjectGuid, CityVisitRecord> s_cityVisits;
static std::mutex s_cityVisitsMutex;
static uint64_t s_nextCityRequestId = 1;

// -----------------------------------------------------------------------------
// ARRIVAL FLOOR & ANTI-FALL ENGINE (mod-twow-arrival-floor)
// -----------------------------------------------------------------------------
struct ArrivalFloorEntry
{
    ObjectGuid botGuid;
    uint32_t mapId = 0;
    float arrivalX = 0.0f;
    float arrivalY = 0.0f;
    float arrivalZ = 0.0f;
    uint32_t arrivedAt = 0;
    uint32_t holdDurationMs = 5000;
    uint32_t lifts = 0;
};

static std::unordered_map<ObjectGuid, ArrivalFloorEntry> s_arrivalFloors;
static std::mutex s_arrivalFloorMutex;
static std::atomic<uint32_t> s_statsArrivalLifts{0};

float NativeTaskAdapter::SampleFloorHeight(uint32_t mapId, float x, float y, float initialZ, float searchRange)
{
    Map* map = sMapMgr.FindMap(mapId);
    if (!map)
        return initialZ;

    float sampledZ = map->GetHeight(x, y, initialZ + 2.0f, true, searchRange);
    if (sampledZ > -2000.0f && std::abs(sampledZ - initialZ) <= searchRange)
        return sampledZ;

    return initialZ;
}

void NativeTaskAdapter::RegisterArrivalFloor(Player* bot, uint32_t mapId, float x, float y, float z, uint32_t holdDurationMs)
{
    if (!bot)
        return;

    if (!PopulationPolicy::Instance().IsArrivalFloorHoldEnabled())
        return;

    ArrivalFloorEntry entry;
    entry.botGuid = bot->GetObjectGuid();
    entry.mapId = mapId;
    entry.arrivalX = x;
    entry.arrivalY = y;
    entry.arrivalZ = z;
    entry.arrivedAt = static_cast<uint32_t>(time(nullptr));
    entry.holdDurationMs = holdDurationMs;
    entry.lifts = 0;

    std::lock_guard<std::mutex> lock(s_arrivalFloorMutex);
    s_arrivalFloors[bot->GetObjectGuid()] = entry;
}

void NativeTaskAdapter::RemoveArrivalFloor(ObjectGuid botGuid)
{
    std::lock_guard<std::mutex> lock(s_arrivalFloorMutex);
    s_arrivalFloors.erase(botGuid);
}

uint32_t NativeTaskAdapter::GetActiveArrivalFloorHolds()
{
    std::lock_guard<std::mutex> lock(s_arrivalFloorMutex);
    return static_cast<uint32_t>(s_arrivalFloors.size());
}

uint32_t NativeTaskAdapter::GetArrivalLiftsCount()
{
    return s_statsArrivalLifts.load(std::memory_order_relaxed);
}

// -----------------------------------------------------------------------------
// ASYNCHRONOUS PENDING TELEPORTS & RATE LIMITING / BACKOFF ENGINE
// -----------------------------------------------------------------------------
struct PendingTeleportRequest
{
    ObjectGuid botGuid;
    enum class TargetType : uint8_t { Zone = 0, City = 1 } targetType = TargetType::Zone;
    uint8_t newLevel = 0;
    uint8_t teamId = 0;
    CityId cityId = CityId::Stormwind;
    uint32_t enqueuedAt = 0;
};

static std::unordered_map<ObjectGuid, PendingTeleportRequest> s_pendingTeleports;
static std::mutex s_pendingTeleportsMutex;

static std::deque<uint32_t> s_recentRelocationTimes;
static std::unordered_map<ObjectGuid, uint32_t> s_botEarlyDepartureBackoff;
static std::unordered_map<ObjectGuid, uint32_t> s_botLastTeleportTime;
static std::mutex s_relocationThrottleMutex;

static constexpr uint32_t DEFAULT_MAX_RELOCATIONS_PER_HOUR = 300;
static constexpr uint32_t EARLY_DEPARTURE_THRESHOLD_SEC = 30;
static constexpr uint32_t EARLY_DEPARTURE_BACKOFF_SEC = 120;
static constexpr uint32_t PENDING_TELEPORT_TTL_SEC = 60;

static bool CanPerformRelocation(Player* bot, std::string* outReason = nullptr)
{
    if (!bot || !bot->IsInWorld())
    {
        if (outReason) *outReason = "NotInWorld";
        return false;
    }

    uint32_t now = static_cast<uint32_t>(time(nullptr));
    std::lock_guard<std::mutex> lock(s_relocationThrottleMutex);

    while (!s_recentRelocationTimes.empty() && now - s_recentRelocationTimes.front() > 3600)
    {
        s_recentRelocationTimes.pop_front();
    }

    if (s_recentRelocationTimes.size() >= DEFAULT_MAX_RELOCATIONS_PER_HOUR)
    {
        if (outReason) *outReason = "HourlyLimitExceeded";
        return false;
    }

    auto itBackoff = s_botEarlyDepartureBackoff.find(bot->GetObjectGuid());
    if (itBackoff != s_botEarlyDepartureBackoff.end() && now < itBackoff->second)
    {
        if (outReason) *outReason = "EarlyDepartureBackoff";
        return false;
    }

    return true;
}

static void RecordRelocation(Player* bot)
{
    if (!bot)
        return;

    uint32_t now = static_cast<uint32_t>(time(nullptr));
    std::lock_guard<std::mutex> lock(s_relocationThrottleMutex);
    s_recentRelocationTimes.push_back(now);

    auto itLast = s_botLastTeleportTime.find(bot->GetObjectGuid());
    if (itLast != s_botLastTeleportTime.end() && (now - itLast->second) < EARLY_DEPARTURE_THRESHOLD_SEC)
    {
        s_botEarlyDepartureBackoff[bot->GetObjectGuid()] = now + EARLY_DEPARTURE_BACKOFF_SEC;
    }
    s_botLastTeleportTime[bot->GetObjectGuid()] = now;
}

void NativeTaskAdapter::Clear()
{
    {
        std::lock_guard<std::mutex> lock(s_cityVisitsMutex);
        s_cityVisits.clear();
    }
    {
        std::lock_guard<std::mutex> lock(s_arrivalFloorMutex);
        s_arrivalFloors.clear();
    }
    {
        std::lock_guard<std::mutex> lock(s_pendingTeleportsMutex);
        s_pendingTeleports.clear();
    }
    {
        std::lock_guard<std::mutex> lock(s_relocationThrottleMutex);
        s_recentRelocationTimes.clear();
        s_botEarlyDepartureBackoff.clear();
        s_botLastTeleportTime.clear();
    }
}

void NativeTaskAdapter::ApplyCityArrivalProtocol(Player* bot, CityId cityId)
{
    (void)cityId;
    if (!bot || !bot->IsInWorld() || !bot->IsAlive())
        return;

    bot->StopMoving();
    if (bot->GetMotionMaster())
        bot->GetMotionMaster()->Clear(false);

#if defined(HAVE_TORTOISEBOTS)
    PlayerbotAI* ai = PlayerbotAIStorage::Instance().GetAI(bot);
    if (ai)
    {
        // 1. Full AI reset to clean up stale open-world travel targets, expired combat state, and queues
        ai->Reset(true);

        // 2. Configure non-combat strategies to enforce pure native TortoiseBots city protocol
        // Drop open-world grinding and travel, and activate native RPG strategy family
        ai->ChangeStrategy("-travel,-grind,+rpg,+collision", BotState::BOT_STATE_NON_COMBAT);
    }
#elif defined(HAVE_LEGACY_PLAYERBOTS)
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (ai)
    {
        ai->ChangeStrategy("-travel,-grind,+rpg", BotState::BOT_STATE_NON_COMBAT);
    }
#endif
}

TaskAdmissionResult NativeTaskAdapter::RequestCityVisit(Player* bot, CityId cityId,
                                                        uint32_t minDwellDurationMs,
                                                        uint32_t maxDwellDurationMs,
                                                        TransitMode transitMode,
                                                        uint32_t configGeneration,
                                                        uint64_t& outRequestId)
{
    outRequestId = 0;
    if (!bot || !IsInWorldAndReady(bot))
        return TaskAdmissionResult::Busy;

    if (!IsFreeBot(bot))
        return TaskAdmissionResult::Protected;

    const CityDefinition* def = ReadOnlyCatalog::Instance().GetCity(cityId);
    if (!def)
        return TaskAdmissionResult::UnsupportedCity;

    bool isVisiting = false;
    {
        std::lock_guard<std::mutex> lock(s_cityVisitsMutex);
        auto it = s_cityVisits.find(bot->GetObjectGuid());
        if (it != s_cityVisits.end())
            return TaskAdmissionResult::AlreadyActive;

        outRequestId = ++s_nextCityRequestId;
        CityVisitRecord rec;
        rec.requestId = outRequestId;
        rec.botGuid = bot->GetObjectGuid();
        rec.cityId = cityId;
        rec.requestedAt = static_cast<uint32_t>(time(nullptr));
        rec.arrivedAt = 0;
        rec.lastPulseAt = 0;
        rec.minDwellDurationMs = minDwellDurationMs;
        rec.maxDwellDurationMs = maxDwellDurationMs;
        rec.transitMode = transitMode;
        rec.configGeneration = configGeneration;

        if (transitMode == TransitMode::Teleport && !IsBotInCity(bot, cityId))
        {
            if (bot->IsMounted())
                bot->Unmount();

            TeleportDestinationConfig customDest;
            uint32_t landingMap = def->mapId;
            float landingX = 0.0f;
            float landingY = 0.0f;
            float landingZ = 0.0f;
            float landingO = 0.0f;

            if (PopulationPolicy::Instance().GetCityLandingDestination(cityId, customDest))
            {
                landingMap = customDest.mapId;
                landingX = customDest.x;
                landingY = customDest.y;
                landingZ = customDest.z;
                landingO = customDest.o;
            }
            else
            {
#if defined(TEST_DOUBLES_MODE)
                landingX = def->centerX;
                landingY = def->centerY;
                landingZ = def->centerZ;
                landingO = 0.0f;
#else
                if (PopulationPolicy::Instance().GetCityLandingTarget() == CityLandingTarget::Bank)
                {
                    landingX = def->bankX;
                    landingY = def->bankY;
                    landingZ = def->bankZ;
                    landingO = def->bankO;
                }
                else
                {
                    // Default: Teleport target using core .teleport command location (game_tele)
                    const GameTele* tele = def->teleName ? sObjectMgr.GetGameTele(def->teleName) : nullptr;
                    if (!tele && def->name)
                        tele = sObjectMgr.GetGameTele(def->name);

                    if (tele)
                    {
                        landingMap = tele->mapId;
                        landingX = tele->x;
                        landingY = tele->y;
                        landingZ = tele->z;
                        landingO = tele->o;
                    }
                    else
                    {
                        landingX = def->teleX;
                        landingY = def->teleY;
                        landingZ = def->teleZ;
                        landingO = def->teleO;
                    }
                }
#endif
            }

#if !defined(TEST_DOUBLES_MODE)
            // Disperse arrival coordinates slightly across a 1.0 to 2.5 yard radius
            // so multiple bots arriving inside the bank do not stack on the exact same tile.
            float angle = static_cast<float>(rand() % 628) / 100.0f;
            float radius = 1.0f + static_cast<float>(rand() % 15) / 10.0f;
            landingX += std::cos(angle) * radius;
            landingY += std::sin(angle) * radius;
            landingO = angle;

            // Cross-map dynamic floor height sampling (mod-twow-arrival-floor)
            landingZ = SampleFloorHeight(landingMap, landingX, landingY, landingZ, 15.0f);
#endif

            bot->TeleportTo(landingMap, landingX, landingY, landingZ, landingO);
            RegisterArrivalFloor(bot, landingMap, landingX, landingY, landingZ,
                                 PopulationPolicy::Instance().GetArrivalHoldDurationMs());
            rec.state = CityVisitRecord::Traveling;
            rec.arrivedAt = 0;
            rec.lastPulseAt = 0;
        }
        else if (IsBotInCity(bot, cityId))
        {
            rec.state = CityVisitRecord::Visiting;
            rec.arrivedAt = rec.requestedAt;
            rec.lastPulseAt = rec.requestedAt;
        }
        else
        {
            rec.state = CityVisitRecord::Traveling;
            rec.arrivedAt = 0;
            rec.lastPulseAt = 0;
        }

        s_cityVisits[bot->GetObjectGuid()] = rec;
        isVisiting = (rec.state == CityVisitRecord::Visiting);
    }

    if (isVisiting)
    {
        ApplyCityArrivalProtocol(bot, cityId);
    }
    else if (transitMode != TransitMode::Teleport)
    {
#if defined(HAVE_TORTOISEBOTS)
        PlayerbotAI* ai = PlayerbotAIStorage::Instance().GetAI(bot);
        if (ai)
        {
            ai->ChangeStrategy("+travel", BotState::BOT_STATE_NON_COMBAT);
            ai->DoSpecificAction("choose travel target", Event(), true);
        }
#elif defined(HAVE_LEGACY_PLAYERBOTS)
        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (ai)
        {
            ai->ChangeStrategy("+travel", BotState::BOT_STATE_NON_COMBAT);
            ai->DoSpecificAction("choose travel target", Event(), true);
        }
#endif
    }

    return TaskAdmissionResult::Accepted;
}

TaskAdmissionResult NativeTaskAdapter::RequestCityVisit(Player* bot, CityId cityId,
                                                        uint32_t dwellDurationMs,
                                                        uint32_t configGeneration,
                                                        uint64_t& outRequestId)
{
    return RequestCityVisit(bot, cityId, dwellDurationMs, dwellDurationMs, TransitMode::Travel, configGeneration, outRequestId);
}

bool NativeTaskAdapter::CancelCityVisit(ObjectGuid botGuid, const std::string& ownerId)
{
    (void)ownerId;
    std::lock_guard<std::mutex> lock(s_cityVisitsMutex);
    auto it = s_cityVisits.find(botGuid);
    if (it == s_cityVisits.end())
        return false;

    s_cityVisits.erase(it);
    return true;
}

bool NativeTaskAdapter::HasActiveCityVisit(ObjectGuid botGuid)
{
    std::lock_guard<std::mutex> lock(s_cityVisitsMutex);
    return s_cityVisits.find(botGuid) != s_cityVisits.end();
}

CityId NativeTaskAdapter::GetTargetCity(ObjectGuid botGuid)
{
    std::lock_guard<std::mutex> lock(s_cityVisitsMutex);
    auto it = s_cityVisits.find(botGuid);
    if (it != s_cityVisits.end())
        return it->second.cityId;
    return CityId::None;
}

uint32_t NativeTaskAdapter::GetCityInboundCount(CityId cityId)
{
    std::lock_guard<std::mutex> lock(s_cityVisitsMutex);
    uint32_t count = 0;
    for (const auto& pair : s_cityVisits)
    {
        if (pair.second.cityId == cityId && pair.second.state == CityVisitRecord::Traveling)
            ++count;
    }
    return count;
}

uint32_t NativeTaskAdapter::GetCityResidentCount(CityId cityId)
{
    const CityDefinition* def = ReadOnlyCatalog::Instance().GetCity(cityId);
    if (!def)
        return 0;

    uint32_t count = 0;
#if defined(HAVE_TORTOISEBOTS) || defined(HAVE_LEGACY_PLAYERBOTS)
    HashMapHolder<Player>::MapType& players = sObjectAccessor.GetPlayers();
    for (auto& pair : players)
    {
        Player* p = pair.second;
        if (p && p->IsInWorld() && IsBot(p) && IsBotInCity(p, cityId))
            ++count;
    }
#endif
    return count;
}

bool NativeTaskAdapter::IsBotInCity(Player* bot, CityId cityId)
{
    if (!bot)
        return false;

    const CityDefinition* def = ReadOnlyCatalog::Instance().GetCity(cityId);
    if (!def || bot->GetMapId() != def->mapId)
        return false;

    float dx = bot->GetPositionX() - def->centerX;
    float dy = bot->GetPositionY() - def->centerY;
    float dz = bot->GetPositionZ() - def->centerZ;
    return (dx * dx + dy * dy + dz * dz) <= (def->radius * def->radius);
}

void NativeTaskAdapter::Update(uint32_t diff)
{
    (void)diff;
    uint32_t now = static_cast<uint32_t>(time(nullptr));
    std::lock_guard<std::mutex> lock(s_cityVisitsMutex);

    for (auto it = s_cityVisits.begin(); it != s_cityVisits.end(); )
    {
        Player* bot = ObjectAccessor::FindPlayer(it->first);
        if (!bot || !bot->IsInWorld() || !bot->IsAlive() || !IsFreeBot(bot))
        {
            it = s_cityVisits.erase(it);
            continue;
        }

        if (it->second.state == CityVisitRecord::Traveling)
        {
            // Wait until teleport/travel has completed and player is in world and physically in city
            if (!bot->IsBeingTeleported() && IsBotInCity(bot, it->second.cityId))
            {
                it->second.state = CityVisitRecord::Visiting;
                it->second.arrivedAt = now;
                it->second.lastPulseAt = now;
                ApplyCityArrivalProtocol(bot, it->second.cityId);
            }
            else if (now - it->second.requestedAt > 900)
            {
                it = s_cityVisits.erase(it);
                continue;
            }
        }
        else if (it->second.state == CityVisitRecord::Visiting)
        {
            if (!IsBotInCity(bot, it->second.cityId))
            {
                it = s_cityVisits.erase(it);
                continue;
            }

            // State maintenance: ensure visiting bot maintains native TortoiseBots city protocol
            if (now - it->second.lastPulseAt >= 5)
            {
                it->second.lastPulseAt = now;
#if defined(HAVE_TORTOISEBOTS)
                PlayerbotAI* ai = PlayerbotAIStorage::Instance().GetAI(bot);
                if (ai)
                {
                    if (ai->HasStrategy("travel", BotState::BOT_STATE_NON_COMBAT))
                        ai->ChangeStrategy("-travel", BotState::BOT_STATE_NON_COMBAT);
                    if (ai->HasStrategy("grind", BotState::BOT_STATE_NON_COMBAT))
                        ai->ChangeStrategy("-grind", BotState::BOT_STATE_NON_COMBAT);
                    if (!ai->HasStrategy("rpg", BotState::BOT_STATE_NON_COMBAT))
                        ai->ChangeStrategy("+rpg", BotState::BOT_STATE_NON_COMBAT);
                }
#endif
            }

            uint32_t elapsedSec = now - it->second.arrivedAt;
            uint32_t minDwellSec = it->second.minDwellDurationMs / 1000;
            uint32_t maxDwellSec = it->second.maxDwellDurationMs / 1000;

            bool release = false;
            if (elapsedSec >= minDwellSec)
            {
                if (AreCityErrandsSatisfied(bot, it->second.cityId))
                    release = true;
                else if (elapsedSec >= maxDwellSec)
                    release = true;
            }

            if (release)
            {
#if defined(HAVE_TORTOISEBOTS)
                PlayerbotAI* ai = PlayerbotAIStorage::Instance().GetAI(bot);
                if (ai)
                {
                    ai->Reset(true);
                    ai->ResetStrategies();
                    ai->ChangeStrategy("-rpg,-rpg quest,-rpg vendor,-rpg explore,-rpg maintenance,-rpg craft,-rpg guild", BotState::BOT_STATE_NON_COMBAT);
                    ai->ChangeStrategy("+travel,+grind", BotState::BOT_STATE_NON_COMBAT);
                    ai->DoSpecificAction("choose travel target", Event(), true);
                }
#elif defined(HAVE_LEGACY_PLAYERBOTS)
                PlayerbotAI* ai = bot->GetPlayerbotAI();
                if (ai)
                {
                    ai->ChangeStrategy("-rpg", BotState::BOT_STATE_NON_COMBAT);
                    ai->ChangeStrategy("+travel,+grind", BotState::BOT_STATE_NON_COMBAT);
                    ai->DoSpecificAction("choose travel target", Event(), true);
                }
#endif
                if (it->second.transitMode == TransitMode::Teleport)
                {
                    // City to World Teleport: Teleport back to appropriate outdoor leveling zone with full strategy reset
                    TeleportBotToLevelZone(bot, bot->GetLevel(), bot->GetTeamId());
                }

                it = s_cityVisits.erase(it);
                continue;
            }
        }

        ++it;
    }

    // -------------------------------------------------------------------------
    // ArrivalFloor Anti-Fall & WMO Floor Hold Engine (mod-twow-arrival-floor)
    // -------------------------------------------------------------------------
    if (PopulationPolicy::Instance().IsArrivalFloorHoldEnabled())
    {
        std::vector<ObjectGuid> expiredOrMoved;
        {
            std::lock_guard<std::mutex> lock(s_arrivalFloorMutex);
            for (auto& pair : s_arrivalFloors)
            {
                ArrivalFloorEntry& entry = pair.second;
                Player* bot = sObjectAccessor.FindPlayer(entry.botGuid);
                if (!bot || !bot->IsInWorld() || !bot->IsAlive() || (bot->GetSession() && bot->GetSession()->IsLogingOut()))
                {
                    expiredOrMoved.push_back(pair.first);
                    continue;
                }

                if (bot->IsBeingTeleported())
                    continue;

                if (bot->GetMapId() != entry.mapId)
                {
                    if (now - entry.arrivedAt > 30)
                        expiredOrMoved.push_back(pair.first);
                    continue;
                }

                uint32_t holdSec = entry.holdDurationMs / 1000;
                if (holdSec == 0)
                    holdSec = 5;
                if (now - entry.arrivedAt >= holdSec)
                {
                    expiredOrMoved.push_back(pair.first);
                    continue;
                }

                float dx = bot->GetPositionX() - entry.arrivalX;
                float dy = bot->GetPositionY() - entry.arrivalY;
                if ((dx * dx + dy * dy) > 0.5f * 0.5f)
                {
                    // Bot moved intentionally away from arrival spot: release hold
                    expiredOrMoved.push_back(pair.first);
                    continue;
                }

                if (bot->m_movementInfo.HasMovementFlag(MOVEFLAG_JUMPING))
                {
                    expiredOrMoved.push_back(pair.first);
                    continue;
                }

                // Anti-fall check: bot dropped below arrival floor Z by more than 0.3 yards
                float currentZ = bot->GetPositionZ();
                if (currentZ < entry.arrivalZ - 0.3f && entry.lifts < PopulationPolicy::Instance().GetMaxFloorLifts())
                {
                    bot->NearTeleportTo(entry.arrivalX, entry.arrivalY, entry.arrivalZ, bot->GetOrientation());
                    MovementPacketSender::SendTeleportToObservers(bot, entry.arrivalX, entry.arrivalY, entry.arrivalZ, bot->GetOrientation());
                    entry.lifts++;
                    s_statsArrivalLifts.fetch_add(1, std::memory_order_relaxed);
                }
            }

            for (const auto& guid : expiredOrMoved)
            {
                s_arrivalFloors.erase(guid);
            }
        }
    }

    // -------------------------------------------------------------------------
    // Asynchronous Pending Teleports Queue (Deferred In-Combat / In-Flight Bots)
    // -------------------------------------------------------------------------
    {
        std::vector<PendingTeleportRequest> readyRequests;
        {
            std::lock_guard<std::mutex> pLock(s_pendingTeleportsMutex);
            for (auto it = s_pendingTeleports.begin(); it != s_pendingTeleports.end(); )
            {
                Player* bot = sObjectAccessor.FindPlayer(it->first);
                if (!bot || !bot->IsInWorld() || !bot->IsAlive() || !IsFreeBot(bot))
                {
                    it = s_pendingTeleports.erase(it);
                    continue;
                }

                if (now - it->second.enqueuedAt > PENDING_TELEPORT_TTL_SEC)
                {
                    it = s_pendingTeleports.erase(it);
                    continue;
                }

                if (IsBotSafeForDispersal(bot))
                {
                    readyRequests.push_back(it->second);
                    it = s_pendingTeleports.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }

        for (const auto& req : readyRequests)
        {
            Player* bot = sObjectAccessor.FindPlayer(req.botGuid);
            if (!bot || !bot->IsInWorld() || !bot->IsAlive())
                continue;

            if (req.targetType == PendingTeleportRequest::TargetType::Zone)
                TeleportBotToLevelZone(bot, req.newLevel, req.teamId);
            else if (req.targetType == PendingTeleportRequest::TargetType::City)
                TeleportBotToCity(bot, req.cityId);
        }
    }
}

bool NativeTaskAdapter::AreCityErrandsSatisfied(Player* bot, CityId cityId)
{
    if (!bot || !bot->IsInWorld() || !bot->IsAlive())
        return true;

    if (!IsBotInCity(bot, cityId))
        return true;

#if defined(HAVE_TORTOISEBOTS)
    PlayerbotAI* ai = PlayerbotAIStorage::Instance().GetAI(bot);
    if (!ai || !ai->GetAiObjectContext())
        return true;

    // If bot currently has an active RPG target, it is actively running an errand
    GuidPosition rpgTarget = ai->GetAiObjectContext()->GetValue<GuidPosition>("rpg target")->Get();
    if (rpgTarget && rpgTarget.GetWorldObject(bot->GetInstanceId()))
        return false;

    // Check if there are unvisited potential targets
    std::list<ObjectGuid> possibleTargets = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("possible rpg targets")->Get();
    if (possibleTargets.empty())
        return true;

    return false;
#elif defined(HAVE_LEGACY_PLAYERBOTS)
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai || !ai->GetAiObjectContext())
        return true;
    return !ai->GetAiObjectContext()->GetValue<GuidPosition>("rpg target")->Get();
#else
    return true;
#endif
}

bool NativeTaskAdapter::DispatchNativeAction(Player* bot, const std::string& actionName)
{
    if (!bot || !IsInWorldAndReady(bot))
        return false;

#if defined(HAVE_TORTOISEBOTS)
    PlayerbotAI* ai = PlayerbotAIStorage::Instance().GetAI(bot);
    if (!ai)
        return false;
    // Native DoSpecificAction invokes Engine::ExecuteAction which executes isUseful() and isPossible()
    return ai->DoSpecificAction(actionName, Event(), true);
#elif defined(HAVE_LEGACY_PLAYERBOTS)
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;
    return ai->DoSpecificAction(actionName, Event(), true);
#else
    (void)actionName;
    return false;
#endif
}

bool NativeTaskAdapter::IsBotTraveling(Player* bot)
{
    if (!bot)
        return false;

#if defined(HAVE_TORTOISEBOTS)
    PlayerbotAI* ai = PlayerbotAIStorage::Instance().GetAI(bot);
    if (!ai || !ai->GetAiObjectContext())
        return false;
    TravelTarget* tt = ai->GetAiObjectContext()->GetValue<TravelTarget*>("travel target")->Get();
    if (tt && tt->GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL)
        return true;
#endif
    return false;
}

std::string NativeTaskAdapter::GetBotTravelStatusString(Player* bot)
{
    if (!bot)
        return "Unknown";

#if defined(HAVE_TORTOISEBOTS)
    PlayerbotAI* ai = PlayerbotAIStorage::Instance().GetAI(bot);
    if (!ai || !ai->GetAiObjectContext())
        return "NoAI";
    TravelTarget* tt = ai->GetAiObjectContext()->GetValue<TravelTarget*>("travel target")->Get();
    if (!tt)
        return "NoTarget";

    switch (tt->GetStatus())
    {
        case TravelStatus::TRAVEL_STATUS_NONE:     return "None";
        case TravelStatus::TRAVEL_STATUS_PREPARE:  return "Prepare";
        case TravelStatus::TRAVEL_STATUS_READY:    return "Ready";
        case TravelStatus::TRAVEL_STATUS_TRAVEL:   return "Traveling";
        case TravelStatus::TRAVEL_STATUS_WORK:     return "Working";
        case TravelStatus::TRAVEL_STATUS_COOLDOWN: return "Cooldown";
        case TravelStatus::TRAVEL_STATUS_EXPIRED:  return "Expired";
        default:                                   return "Active";
    }
#else
    return "Idle";
#endif
}

// -----------------------------------------------------------------------------
// LEVEL ADJUSTMENT & PROVISIONING DATA
// -----------------------------------------------------------------------------

struct TeleportZoneDestination
{
    uint32_t mapId;
    float x;
    float y;
    float z;
    float o;
    uint32_t zoneId;  // Area/Zone ID for homebind and resting (0 = dynamic lookup via sTerrainMgr)
    uint32_t weight;  // Priority weight (6 = Major Hub, 3 = Outpost, 1 = Flavor/Custom)
    const char* name; // Hub / Inn description
    bool hasInn;      // True if destination features a resting Innkeeper; false for wilderness outposts
};

static const TeleportZoneDestination* PickWeightedDestination(const std::vector<TeleportZoneDestination>& pool)
{
    if (pool.empty())
        return nullptr;

    uint32_t totalWeight = 0;
    for (const auto& dest : pool)
        totalWeight += (dest.weight > 0 ? dest.weight : 1);

    if (totalWeight == 0)
        return &pool[rand() % pool.size()];

    uint32_t roll = urand(0, totalWeight - 1);
    uint32_t currentWeight = 0;

    for (const auto& dest : pool)
    {
        currentWeight += (dest.weight > 0 ? dest.weight : 1);
        if (roll < currentWeight)
            return &dest;
    }

    return &pool.back();
}

struct StarterValleyArea
{
    uint32_t mapId;
    float cx;
    float cy;
    float cz;
    float radius;
    uint8_t teamId;
};

static const StarterValleyArea s_StartingAreas[] =
{
    // Alliance starter valleys
    { 0, -8949.9f,  -132.5f,  83.5f, 250.0f, 0 }, // Northshire Valley (Human)
    { 0, -6240.3f,   331.0f, 382.8f, 250.0f, 0 }, // Coldridge Valley (Dwarf / Gnome)
    { 1, 10311.3f,   832.5f, 1326.4f, 250.0f, 0 }, // Shadowglen (Night Elf)
    { 0,  3322.0f, -2448.0f, 107.2f, 250.0f, 0 }, // Thalassian Highlands (High Elf - Turtle WoW)

    // Horde starter valleys
    { 1,  -618.0f, -4251.0f,  38.0f, 250.0f, 1 }, // Valley of Trials (Orc / Troll)
    { 1, -2917.6f,  -258.0f,  52.9f, 250.0f, 1 }, // Red Cloud Mesa (Tauren)
    { 0,  1676.7f,  1678.3f, 121.7f, 250.0f, 1 }, // Deathknell (Undead)
    { 1,  -275.6f, -7474.6f,  73.2f, 250.0f, 1 }  // Blackstone Island (Goblin - Turtle WoW)
};
static constexpr size_t s_NumStartingAreas = sizeof(s_StartingAreas) / sizeof(s_StartingAreas[0]);

// Turtle WoW Zone Level Chart - Canonical Hardcoded Leveling Destinations & Inns per Bracket (Prioritized)
static const std::vector<TeleportZoneDestination> s_AllianceBracketZones[7] =
{
    // Bracket 0: 1-9 (Elwynn Forest, Dun Morogh, Teldrassil, Thalassian Highlands)
    {
        { 0, -8921.09f,  -119.14f,   82.20f, 5.83f, 12,   6, "Northshire Abbey", true },
        { 0, -9448.55f,    68.24f,   56.32f, 2.11f, 12,   6, "Lion's Pride Inn (Goldshire)", true },
        { 0, -6231.77f,   332.99f,  383.17f, 0.48f, 1,    6, "Anvilmar (Coldridge)", true },
        { 0, -5597.31f,  -483.40f,  396.98f, 3.18f, 1,    6, "Thunderbrew Distillery (Kharanos)", true },
        { 0, -5385.04f,   310.28f,  394.15f, 5.20f, 1,    3, "Brewnall Village", false },
        { 1, 10334.00f,   833.90f, 1326.11f, 3.62f, 141,  6, "Shadowglen", true },
        { 1,  9848.37f,   966.95f, 1306.38f, 3.77f, 141,  6, "Dolanaar Inn", true },
        { 0,  3321.97f, -2447.81f,  107.18f, 3.47f, 5225, 3, "Thalassian Academy", false },
        { 0,  3625.95f, -2434.33f,   67.09f, 0.07f, 5225, 3, "Thalassian Highlands", false },
        { 0,  4321.99f, -2806.02f,    5.10f, 3.14f, 2040, 6, "Alah'Thalas City", true }
    },
    // Bracket 1: 10-19 (Westfall Villages, Loch Modan, Darkshore, Ratchet, Redridge/Wetlands, Anchor's Edge)
    {
        { 0, -10624.50f,  1096.66f,   33.76f, 1.31f, 40,   6, "Sentinel Hill Inn", true },
        { 0, -10128.70f,  1055.21f,   36.43f, 2.44f, 40,   3, "Saldean's Farm", false },
        { 0, -10986.70f,  1542.75f,   44.79f, 2.62f, 40,   3, "Moonbrook", false },
        { 0,  -5352.54f, -2948.53f,  323.78f, 5.34f, 38,   6, "Thelsamar Stoutlager Inn", true },
        { 0,  -5650.46f, -4290.58f,  407.81f, 2.03f, 38,   3, "Farstrider Lodge", false },
        { 1,   6376.26f,   558.12f,   15.11f, 2.59f, 148,  6, "Auberdine Inn", true },
        { 1,   -956.66f, -3754.71f,    5.33f, 1.00f, 17,   3, "Ratchet Shady Rest Inn", true },
        { 0,  -9266.59f, -2188.77f,   64.09f, 2.10f, 44,   6, "Lakeshire Town Hall & Inn", true },
        { 0,  -3769.32f,  -744.26f,    8.01f, 1.96f, 11,   3, "Deepwater Tavern (Menethil)", true },
        { 1,  -1541.74f, -4926.88f,    5.72f, 2.82f, 14,   2, "Anchor's Edge (Durotar)", false }
    },
    // Bracket 2: 20-29 (Redridge, Duskwood, Wetlands, Ashenvale, Stonetalon, Hillsbrad, Thousand Needles, Balor, Gnomeregan, Northwind)
    {
        { 0,  -9266.59f, -2188.77f,   64.09f, 2.10f, 44,   3, "Lakeshire Inn", true },
        { 0, -10573.00f, -1182.51f,   28.01f, 0.31f, 10,   6, "Scarlet Raven Inn (Darkshire)", true },
        { 0, -10742.20f,   330.57f,   38.25f, 0.55f, 10,   3, "Raven Hill Outpost", false },
        { 0,  -3769.32f,  -744.26f,    8.01f, 1.96f, 11,   6, "Deepwater Tavern (Menethil)", true },
        { 0,  -3951.50f, -1331.74f,  148.73f, 4.36f, 11,   3, "Dun Agrath", false },
        { 1,   2676.19f,  -422.91f,  107.12f, 0.65f, 331,  6, "Astranaar Inn", true },
        { 1,   2678.38f,  1497.46f,  233.87f, 6.26f, 406,  3, "Stonetalon Peak", false },
        { 1,    875.28f,  -836.36f,  170.90f, 0.00f, 406,  1, "Bael Hardul", false },
        { 0,   -853.22f,  -533.53f,    9.99f, 0.24f, 267,  6, "Southshore Inn", true },
        { 1,  -4491.88f,  -775.89f,  -39.52f, 0.00f, 400,  3, "Thalanaar", false },
        { 1,  -6221.35f, -3927.64f,  -58.75f, 0.76f, 400,  3, "Mirage Raceway Hotel", true },
        { 0,  -9199.12f,  2573.07f,    9.50f, 0.40f, 5561, 1, "SI:7 Outpost (Balor Island)", false },
        { 0,  -4907.17f,   612.23f,  384.86f, 5.55f, 1,    3, "Gnomeregan Reclamation Facility", true },
        { 0,  -7627.77f,   623.91f,   25.00f, 1.20f, 5581, 3, "Ambershire Inn (Northwind)", true }
    },
    // Bracket 3: 30-39 (Arathi, Alterac, Desolace, STV, Dustwallow, Swamp of Sorrows, Badlands, Gilneas, Grim Reaches)
    {
        { 0,  -1246.61f, -2529.32f,   20.61f, 0.74f, 45,   6, "Refuge Pointe Outpost", false },
        { 0,    370.76f,  -491.36f,  175.36f, 5.38f, 36,   3, "Sofera's Nook", false },
        { 1,    139.24f,  1325.82f,  193.50f, 0.56f, 405,  3, "Nijel's Point Tavern", true },
        { 0, -11322.40f,  -202.49f,   75.64f, 0.43f, 33,   3, "Rebel Camp", false },
        { 0, -14297.20f,   530.99f,    8.78f, 3.99f, 33,   6, "The Salty Sailor Tavern (Booty Bay)", true },
        { 1,  -3641.30f, -4358.93f,    8.35f, 3.82f, 15,   6, "Theramore Harbor Inn", true },
        { 0, -10345.40f, -2773.42f,   21.99f, 5.08f, 8,    3, "Misty Reed Post", false },
        { 0,  -6779.20f, -3423.64f,  241.67f, 0.65f, 3,    3, "Mirage Flats", false },
        { 0,  -2165.31f,   974.40f,    2.22f, 2.72f, 5179, 3, "Ravenshire Inn (Gilneas)", true },
        { 815,-1095.44f,  2234.75f,  182.86f, 2.60f, 5208, 1, "Gilneas City", false },
        { 0,  -4944.70f, -4848.32f,  320.00f, 0.50f, 5602, 3, "Dun Kithas Inn (Grim Reaches)", true }
    },
    // Bracket 4: 40-49 (Hinterlands, Feralas, Tanaris, Searing Gorge, Blasted Lands, Azshara, Lapidis, Icepoint, Maraudon)
    {
        { 0,    260.37f, -2125.21f,  119.57f, 3.18f, 47,   6, "Aerie Peak Inn", true },
        { 1,  -4317.47f,  3287.35f,   18.29f, 3.13f, 357,  6, "Feathermoon Stronghold Inn", true },
        { 1,  -7177.15f, -3785.34f,    8.37f, 6.10f, 440,  6, "Gadgetzan Inn", true },
        { 0,  -6506.47f, -1149.95f,  307.71f, 4.18f, 51,   3, "Thorium Point Outpost", false },
        { 0, -10999.80f, -3380.08f,   62.25f, 4.64f, 4,    3, "Nethergarde Keep Inn", true },
        { 1,   2735.06f, -3867.44f,   98.65f, 3.56f, 16,   3, "Talrendis Point Outpost", false },
        { 0, -11864.90f,  3188.40f,   20.00f, 0.19f, 409,  2, "Caelan's Rest (Lapidis Isle)", true },
        { 1,  13675.00f, -6593.94f,    3.04f, 0.88f, 5024, 1, "Icepoint Rock Outpost", false },
        { 1,  -1419.13f,  2908.14f,  137.46f, 1.57f, 405,  1, "Valley of the Centaur", false }
    },
    // Bracket 5: 50-59 (WPL, EPL, Felwood, Burning Steppes, Un'Goro, Winterspring, Silithus, Tel'Abim, Hyjal, Moonglade, Moonwhisper)
    {
        { 0,    931.32f, -1430.11f,   64.67f, 0.00f, 28,   6, "Chillwind Camp Inn", true },
        { 0,   2289.89f, -5281.52f,   82.13f, 4.55f, 139,  6, "Light's Hope Chapel Inn", true },
        { 1,   6205.88f, -1949.63f,  571.29f, 0.00f, 361,  3, "Talonbranch Glade", false },
        { 1,   3986.71f, -1293.58f,  250.14f, 5.75f, 361,  3, "Emerald Sanctuary", false },
        { 0,  -8364.61f, -2738.35f,  185.46f, 3.43f, 46,   3, "Morgan's Vigil Outpost", false },
        { 1,  -6113.82f, -1142.70f, -187.63f, 0.71f, 490,  6, "Marshal's Refuge Camp", true },
        { 1,   6725.69f, -4619.44f,  720.91f, 4.67f, 618,  6, "Everlook Inn", true },
        { 1,  -6818.09f,   733.81f,   41.57f, 2.31f, 1377, 6, "Cenarion Hold Inn", true },
        { 1,  -8892.64f, -6455.32f,    7.80f, 1.53f, 5121, 3, "Tel Co. Basecamp (Tel'Abim)", true },
        { 1,   5497.70f, -3690.70f, 1594.21f, 2.88f, 616,  3, "Nordanaar Sanctuary (Hyjal)", true },
        { 0,  -7494.94f, -1123.49f,  265.55f, 3.31f, 25,   1, "Blackrock Mountain", false },
        { 1,   7654.30f, -2232.87f,  462.11f, 5.97f, 493,  1, "Nighthaven (Moonglade)", true },
        { 0, -10438.80f, -1932.75f,  104.62f, 4.77f, 41,   1, "Deadwind Pass Haven", false },
        { 1,   6458.16f, -5758.45f,   20.00f, 1.10f, 5642, 3, "Sunsworn Camp (Moonwhisper Coast)", false },
        { 1,   8908.09f, -5937.13f,   10.00f, 3.50f, 5642, 3, "Narvalis Point (Moonwhisper Coast)", false }
    },
    // Bracket 6: 60 (Endgame Maximum Level Destinations)
    {
        { 0,    931.32f, -1430.11f,   64.67f, 0.00f, 28,   6, "Chillwind Camp Inn", true },
        { 0,   2289.89f, -5281.52f,   82.13f, 4.55f, 139,  6, "Light's Hope Chapel Inn", true },
        { 0,  -8364.61f, -2738.35f,  185.46f, 3.43f, 46,   3, "Morgan's Vigil Outpost", false },
        { 0,  -6506.47f, -1149.95f,  307.71f, 4.18f, 51,   3, "Thorium Point Outpost", false },
        { 1,  -6818.09f,   733.81f,   41.57f, 2.31f, 1377, 6, "Cenarion Hold Inn", true },
        { 1,   6725.69f, -4619.44f,  720.91f, 4.67f, 618,  6, "Everlook Inn", true },
        { 1,  -6113.82f, -1142.70f, -187.63f, 0.71f, 490,  6, "Marshal's Refuge Camp", true },
        { 1,  -8892.64f, -6455.32f,    7.80f, 1.53f, 5121, 3, "Tel Co. Basecamp (Tel'Abim)", true },
        { 1,   5497.70f, -3690.70f, 1594.21f, 2.88f, 616,  3, "Nordanaar Sanctuary (Hyjal)", true },
        { 0,  -7494.94f, -1123.49f,  265.55f, 3.31f, 25,   1, "Blackrock Mountain", false },
        { 1,   7654.30f, -2232.87f,  462.11f, 5.97f, 493,  1, "Nighthaven (Moonglade)", true },
        { 0, -10438.80f, -1932.75f,  104.62f, 4.77f, 41,   1, "Deadwind Pass Haven", false },
        { 1,   8908.09f, -5937.13f,   10.00f, 3.50f, 5642, 3, "Narvalis Point (Moonwhisper Coast)", false }
    }
};

static const std::vector<TeleportZoneDestination> s_HordeBracketZones[7] =
{
    // Bracket 0: 1-9 (Durotar, Tirisfal Glades, Mulgore, Blackstone Island)
    {
        { 1,  -601.29f, -4296.76f,   37.81f, 1.65f, 14,   6, "Valley of Trials Den", false },
        { 1,   326.81f, -4706.65f,   15.37f, 4.16f, 14,   6, "Razor Hill Barracks & Inn", true },
        { 1,  -828.00f, -4927.10f,   20.16f, 1.58f, 14,   3, "Sen'jin Village", false },
        { 0,  1843.50f,  1590.00f,   93.30f, 3.09f, 85,   6, "Deathknell Tavern", true },
        { 0,  2259.25f,   290.43f,   34.11f, 0.99f, 85,   6, "Gallow's End Tavern (Brill)", true },
        { 1, -2919.35f,  -264.54f,   53.62f, 0.41f, 215,  6, "Camp Narache", false },
        { 1, -2240.91f,  -399.17f,   -9.42f, 2.53f, 215,  6, "Bloodhoof Village Inn", true },
        { 1,  -275.60f, -7474.59f,   73.19f, 2.51f, 5536, 1, "Blackstone Island Pod", false },
        { 1,  -570.74f, -7849.85f,   52.11f, 2.51f, 5536, 3, "Gazzik's Workshop (Goblin)", false }
    },
    // Bracket 1: 10-19 (Northern Barrens, Silverpine Forest, Durotar, Sparkwater, Ashenvale approach)
    {
        { 1,  -452.84f, -2650.76f,   95.52f, 0.24f, 17,   6, "The Crossroads Inn", true },
        { 1, -2363.11f, -1913.78f,   95.78f, 0.17f, 17,   3, "Camp Taurajo Post", false },
        { 1,  -956.66f, -3754.71f,    5.33f, 1.00f, 17,   3, "Ratchet Shady Rest Inn", true },
        { 0,   504.53f,  1539.08f,  129.50f, 1.36f, 130,  6, "The Sepulcher Inn", true },
        { 0,  -388.15f,  1543.67f,   18.16f, 3.10f, 130,  1, "Pyrewood Village Outskirts", false },
        { 1,   326.81f, -4706.65f,   15.37f, 4.16f, 14,   3, "Razor Hill Barracks & Inn", true },
        { 1,  2270.94f, -2538.19f,   93.92f, 0.06f, 331,  3, "Splintertree Post", false },
        { 1,   921.14f, -5064.10f,    6.02f, 3.05f, 14,   6, "Sparkwater Port Inn", true }
    },
    // Bracket 2: 20-29 (Southern Barrens, Ashenvale, Stonetalon, Hillsbrad, Thousand Needles, Balor)
    {
        { 1, -2363.11f, -1913.78f,   95.78f, 0.17f, 17,   3, "Camp Taurajo Post", false },
        { 1,  2270.94f, -2538.19f,   93.92f, 0.06f, 331,  6, "Splintertree Post Inn", true },
        { 1,  3374.71f,   996.97f,    5.19f, 3.82f, 331,  3, "Zoram'gar Outpost", false },
        { 1,   966.15f,   926.50f,  104.65f, 1.27f, 406,  6, "Sun Rock Retreat Inn", true },
        { 1,  1570.92f,  1031.52f,  137.96f, 3.33f, 406,  3, "Malaka'jin Camp", false },
        { 0,   -34.15f,  -923.37f,   54.56f, 0.15f, 267,  6, "Tarren Mill Inn", true },
        { 0,    32.55f,  -676.68f,  127.35f, 4.29f, 267,  1, "Durnholde Outskirts", false },
        { 1, -5431.78f, -2449.38f,   89.28f, 2.33f, 400,  6, "Freewind Post Inn", true },
        { 1, -6221.35f, -3927.64f,  -58.75f, 0.76f, 400,  3, "Mirage Raceway Hotel", true },
        { 0, -9180.10f,  2573.64f,    9.47f, 0.40f, 5561, 1, "Stormbreaker Point (Balor Island)", false }
    },
    // Bracket 3: 30-39 (Arathi, Alterac, Desolace, STV, Dustwallow, Swamp of Sorrows, Badlands, Gilneas, Grim Reaches)
    {
        { 0,  -941.01f, -3526.66f,   70.94f, 3.49f, 45,   6, "Hammerfall Barracks & Inn", true },
        { 0,   370.76f,  -491.36f,  175.36f, 5.38f, 36,   3, "Strahnbrad", false },
        { 1, -1224.46f,  1728.53f,   90.06f, 0.83f, 405,  3, "Ghost Walker Post", false },
        { 1, -1664.79f,  3091.67f,   30.56f, 6.08f, 405,  6, "Shadowprey Village Inn", true },
        { 0, -12414.20f,  146.29f,    3.28f, 1.92f, 33,   6, "Grom'gol Base Camp Inn", true },
        { 0, -14297.20f,  530.99f,    8.78f, 3.99f, 33,   6, "The Salty Sailor Tavern (Booty Bay)", true },
        { 1, -3130.67f, -2908.43f,   34.10f, 1.43f, 15,   6, "Brackenwall Village Inn", true },
        { 1, -4569.57f, -3222.49f,   34.92f, 0.00f, 15,   3, "Mudsprocket Inn", true },
        { 0, -10446.90f, -3261.91f,   20.18f, 5.02f, 8,    6, "Stonard Wayfarer's Rest", true },
        { 0, -6692.48f, -2175.31f,  244.15f, 0.43f, 3,    6, "Kargath Outpost & Inn", true },
        { 0, -1300.59f,  1160.95f,  126.86f, 2.72f, 5179, 2, "Stillward Church (Gilneas)", false },
        { 815,-1095.44f,  2234.75f,  182.86f, 2.60f, 5208, 1, "Gilneas City", false },
        { 0,  -4019.23f, -5283.96f,  285.00f, 3.20f, 5602, 3, "Shatterblade Post Inn (Grim Reaches)", true }
    },
    // Bracket 4: 40-49 (Hinterlands, Feralas, Tanaris, Searing Gorge, Blasted Lands, Azshara, Gillijim, Icepoint, Maraudon)
    {
        { 0,  -557.23f, -4581.27f,    9.59f, 1.02f, 47,   6, "Revantusk Village Inn", true },
        { 1, -4396.70f,   224.84f,   25.41f, 4.94f, 357,  6, "Camp Mojache Inn", true },
        { 1, -7177.15f, -3785.34f,    8.37f, 6.10f, 440,  6, "Gadgetzan Inn", true },
        { 0, -6506.47f, -1149.95f,  307.71f, 4.18f, 51,   3, "Thorium Point Outpost", false },
        { 0, -11182.50f, -3016.67f,    7.42f, 4.00f, 4,    3, "Dreadmaul Hold", false },
        { 1,  3608.59f, -4414.43f,  113.05f, 1.62f, 16,   3, "Valormok Outpost", false },
        { 0, -14011.40f,  2333.21f,   59.85f, 3.84f, 408,  2, "Maul'Ogg Refuge Inn (Gillijim's Isle)", true },
        { 1, 13675.00f, -6593.94f,    3.04f, 0.88f, 5024, 1, "Icepoint Rock Outpost", false },
        { 1,  -1419.13f,  2908.14f,  137.46f, 1.57f, 405,  1, "Valley of the Centaur", false }
    },
    // Bracket 5: 50-59 (WPL, EPL, Felwood, Burning Steppes, Un'Goro, Winterspring, Silithus, Tel'Abim, Hyjal, Moonglade, Moonwhisper)
    {
        { 0,  1711.99f,  -719.76f,   54.34f, 4.66f, 28,   3, "The Bulwark (WPL)", false },
        { 0,  2289.89f, -5281.52f,   82.13f, 4.55f, 139,  6, "Light's Hope Chapel (EPL)", true },
        { 1,  5128.91f,  -343.51f,  355.04f, 3.39f, 361,  6, "Bloodvenom Post Inn", true },
        { 1,  3986.71f, -1293.58f,  250.14f, 5.75f, 361,  3, "Emerald Sanctuary", false },
        { 0, -7501.51f, -2183.08f,  165.93f, 6.07f, 46,   6, "Flame Crest Outpost & Inn", true },
        { 1, -6113.82f, -1142.70f, -187.63f, 0.71f, 490,  6, "Marshal's Refuge Inn", true },
        { 1,  6725.69f, -4619.44f,  720.91f, 4.67f, 618,  6, "Everlook Inn (Winterspring)", true },
        { 1, -6818.09f,   733.81f,   41.57f, 2.31f, 1377, 6, "Cenarion Hold Inn (Silithus)", true },
        { 1, -8892.64f, -6455.32f,    7.80f, 1.53f, 5121, 3, "Tel Co. Basecamp (Tel'Abim)", true },
        { 1,  5497.70f, -3690.70f, 1594.21f, 2.88f, 616,  3, "Nordanaar Sanctuary (Hyjal)", true },
        { 0, -7494.94f, -1123.49f,  265.55f, 3.31f, 25,   1, "Blackrock Mountain Gates", false },
        { 1,  7654.30f, -2232.87f,  462.11f, 5.97f, 493,  1, "Nighthaven (Moonglade)", true },
        { 0, -10438.80f, -1932.75f,  104.62f, 4.77f, 41,   1, "Deadwind Pass Haven", false },
        { 0, -7480.79f, -2903.48f,  226.33f, 0.12f, 46,   6, "Karfang Hold Inn (Burning Steppes)", true },
        { 1,  8305.56f, -6606.98f,   15.00f, 2.10f, 5642, 6, "Moonhoof Village Inn (Moonwhisper Coast)", true },
        { 1,  6707.99f, -6451.35f,   12.00f, 4.80f, 5642, 3, "Moro'gai Village Inn (Moonwhisper Coast)", true }
    },
    // Bracket 6: 60 (Endgame Maximum Level Destinations)
    {
        { 0,  2289.89f, -5281.52f,   82.13f, 4.55f, 139,  6, "Light's Hope Chapel (EPL)", true },
        { 1, -6818.09f,   733.81f,   41.57f, 2.31f, 1377, 6, "Cenarion Hold Inn (Silithus)", true },
        { 0, -7501.51f, -2183.08f,  165.93f, 6.07f, 46,   6, "Flame Crest Outpost & Inn", true },
        { 0,  1711.99f,  -719.76f,   54.34f, 4.66f, 28,   3, "The Bulwark (WPL)", false },
        { 0, -6506.47f, -1149.95f,  307.71f, 4.18f, 51,   3, "Thorium Point Outpost", false },
        { 1,  6725.69f, -4619.44f,  720.91f, 4.67f, 618,  3, "Everlook Inn (Winterspring)", true },
        { 1, -6113.82f, -1142.70f, -187.63f, 0.71f, 490,  3, "Marshal's Refuge Inn", true },
        { 1, -8892.64f, -6455.32f,    7.80f, 1.53f, 5121, 3, "Tel Co. Basecamp (Tel'Abim)", true },
        { 1,  5497.70f, -3690.70f, 1594.21f, 2.88f, 616,  3, "Nordanaar Sanctuary (Hyjal)", true },
        { 0, -7494.94f, -1123.49f,  265.55f, 3.31f, 25,   1, "Blackrock Mountain Gates", false },
        { 1,  7654.30f, -2232.87f,  462.11f, 5.97f, 493,  1, "Nighthaven (Moonglade)", true },
        { 0, -10438.80f, -1932.75f,  104.62f, 4.77f, 41,   1, "Deadwind Pass Haven", false },
        { 0, -7480.79f, -2903.48f,  226.33f, 0.12f, 46,   6, "Karfang Hold Inn (Burning Steppes)", true },
        { 1,  8305.56f, -6606.98f,   15.00f, 2.10f, 5642, 6, "Moonhoof Village Inn (Moonwhisper Coast)", true }
    }
};

bool NativeTaskAdapter::ReconcileBotEquipmentAndState(Player* bot, uint8_t oldLevel, uint8_t newLevel)
{
    if (!bot || !bot->IsInWorld() || !bot->GetSession() || bot->GetSession()->IsLogingOut())
        return false;

#if defined(HAVE_TORTOISEBOTS)
    PlayerbotAI* ai = PlayerbotAIStorage::Instance().GetAI(bot);
    if (!ai)
        return false;

    bool const isFree = sRandomBotFacade.IsFreeBot(bot);
    bool const isOwned = ai->IsOwnedBot() || !isFree;

    PlayerbotFactory factory(bot, newLevel);

    // -------------------------------------------------------------------------
    // 1. Talents & Spells Reconciliation
    // -------------------------------------------------------------------------
    if (PopulationPolicy::Instance().IsSkillsSpellsMountsReconciliationEnabled())
    {
        if (newLevel < oldLevel)
        {
            // Reset spent talents on downscaling to prevent high-tier talents at low levels
            bot->ResetTalents(true);
            if (newLevel >= 10 && !isOwned)
            {
                ai->DoSpecificAction("auto talents");
                PlayerbotFactory::EnsureTalentSpellsSaved(bot);
            }
            // Prune over-level spell ranks
            factory.PruneOverLevelSpellRanks();
        }
        else
        {
            if (newLevel >= 10 && !isOwned)
            {
                ai->DoSpecificAction("auto talents");
                PlayerbotFactory::EnsureTalentSpellsSaved(bot);
            }
            ai->DoSpecificAction("auto learn spell");
            PlayerbotFactory::EnsureSkillRewardedSpells(bot);
        }
    }

    // -------------------------------------------------------------------------
    // 2. Defense, Weapon Skills & Armor Proficiencies Reconciliation
    // -------------------------------------------------------------------------
    if (PopulationPolicy::Instance().IsSkillsSpellsMountsReconciliationEnabled())
    {
        if (newLevel < oldLevel)
        {
            // Downscaling: cap defense and weapon skills down to (newLevel * 5)
            uint32 maxSkillVal = static_cast<uint32>(newLevel) * 5;
            if (bot->GetSkillValue(SKILL_DEFENSE) > maxSkillVal)
                bot->SetSkill(SKILL_DEFENSE, maxSkillVal, maxSkillVal);

            static const uint16 weaponSkills[] = {
                SKILL_SWORDS, SKILL_AXES, SKILL_BOWS, SKILL_GUNS, SKILL_MACES,
                SKILL_2H_SWORDS, SKILL_STAVES, SKILL_2H_MACES, SKILL_2H_AXES,
                SKILL_DAGGERS, SKILL_CROSSBOWS, SKILL_WANDS, SKILL_FIST_WEAPONS,
                SKILL_POLEARMS, SKILL_THROWN
            };
            for (uint16 wSkill : weaponSkills)
            {
                if (bot->GetSkillValue(wSkill) > maxSkillVal)
                    bot->SetSkill(wSkill, maxSkillVal, maxSkillVal);
            }

            // Downscale armor proficiencies: below 40 warriors/paladins lose plate, hunters/shamans lose mail
            uint32 skillLevel = newLevel < 40 ? 0 : 1;
            switch (bot->GetClass())
            {
                case CLASS_WARRIOR:
                case CLASS_PALADIN:
                    bot->SetSkill(SKILL_PLATE_MAIL, skillLevel, skillLevel);
                    break;
                case CLASS_SHAMAN:
                case CLASS_HUNTER:
                    bot->SetSkill(SKILL_MAIL, skillLevel, skillLevel);
                    break;
                default:
                    break;
            }
        }
        else
        {
            // Upscaling: authoritative skill progression
            factory.InitSkills();
            factory.InitAllSkills();
            factory.EnsurePrimaryProfessions();
            factory.EnsureSpecializations();
            if (sPlayerbotAIConfig.professionsGrowWithLevel)
                factory.LearnSpecializationRecipes();
            factory.AddTools();
        }
    }

    // -------------------------------------------------------------------------
    // 3. Riding Skills & Mount Reconciliation (Turtle WoW Canonical Rules)
    // -------------------------------------------------------------------------
    if (PopulationPolicy::Instance().IsSkillsSpellsMountsReconciliationEnabled())
    {
        if (newLevel < oldLevel)
        {
            // If currently mounted, safely dismount
            if (bot->IsMounted())
                bot->Unmount();

            // Downscaling below 60: remove epic mount spells and cap riding skill to 75 (if >= 40) or 0 (if < 40)
            if (newLevel < 60)
            {
                for (uint32 itemId : MountShopPolicy::GetRacialMounts(bot->GetRace(), MountShopPolicy::MountTier::Epic))
                {
                    if (uint32 spellId = ai::MountValue::GetMountSpell(itemId))
                    {
                        if (bot->HasSpell(spellId))
                            bot->RemoveSpell(spellId, false, false);
                    }
                }
                for (auto const& [itemId, spellId] : ai::CollectionMounts())
                {
                    if (ai::MountValue::GetSpeed(spellId) >= 100 && bot->HasSpell(spellId))
                        bot->RemoveSpell(spellId, false, false);
                }
                if (bot->GetSkillValue(SKILL_RIDING) > 75)
                    bot->SetSkill(SKILL_RIDING, (newLevel >= 40 ? 75 : 0), (newLevel >= 40 ? 75 : 0));
            }

            // Downscaling below 40: remove normal mount spells and clear riding skill to 0
            if (newLevel < 40)
            {
                for (uint32 itemId : MountShopPolicy::GetRacialMounts(bot->GetRace(), MountShopPolicy::MountTier::Normal))
                {
                    if (uint32 spellId = ai::MountValue::GetMountSpell(itemId))
                    {
                        if (bot->HasSpell(spellId))
                            bot->RemoveSpell(spellId, false, false);
                    }
                }
                for (auto const& [itemId, spellId] : ai::CollectionMounts())
                {
                    if (bot->HasSpell(spellId))
                        bot->RemoveSpell(spellId, false, false);
                }
                bot->SetSkill(SKILL_RIDING, 0, 0);
            }

            // Downscaling below 18: remove Turtle Mount (30174)
            if (newLevel < 18)
            {
                if (bot->HasSpell(30174))
                    bot->RemoveSpell(30174, false, false);
            }

            // Purge unusable mount items from inventory bags for free bots
            if (!isOwned)
            {
                for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
                {
                    Bag* bagObj = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
                    if (bagObj)
                    {
                        for (uint8 s = 0; s < bagObj->GetBagSize(); ++s)
                        {
                            Item* it = bagObj->GetItemByPos(s);
                            if (it && it->GetProto())
                            {
                                if (ai::MountValue::GetMountSpell(it->GetProto()->ItemId) > 0)
                                {
                                    if (it->GetProto()->RequiredLevel > newLevel ||
                                        (it->GetProto()->RequiredSkill == SKILL_RIDING && it->GetProto()->RequiredSkillRank > bot->GetSkillValue(SKILL_RIDING)))
                                    {
                                        bot->DestroyItem(bag, s, true);
                                    }
                                }
                            }
                        }
                    }
                }
                for (uint8 s = INVENTORY_SLOT_ITEM_START; s < INVENTORY_SLOT_ITEM_END; ++s)
                {
                    Item* it = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, s);
                    if (it && it->GetProto())
                    {
                        if (ai::MountValue::GetMountSpell(it->GetProto()->ItemId) > 0)
                        {
                            if (it->GetProto()->RequiredLevel > newLevel ||
                                (it->GetProto()->RequiredSkill == SKILL_RIDING && it->GetProto()->RequiredSkillRank > bot->GetSkillValue(SKILL_RIDING)))
                            {
                                bot->DestroyItem(INVENTORY_SLOT_BAG_0, s, true);
                            }
                        }
                    }
                }
            }
        }
        else
        {
            // Upscaling: ensure appropriate riding skill and mounts
            if (newLevel >= 60)
                bot->SetSkill(SKILL_RIDING, 150, 150);
            else if (newLevel >= 40)
                bot->SetSkill(SKILL_RIDING, 75, 75);
            factory.InitMounts();
        }
    }

    // -------------------------------------------------------------------------
    // 4. Authoritative Equipment Reconciliation (All Slots)
    // -------------------------------------------------------------------------
    if (PopulationPolicy::Instance().IsEquipmentReconciliationEnabled())
    {
        uint32 maxItemLevel = TortoiseBots::GearItemLevelCap(newLevel,
            sPlayerbotAIConfig.randomGearMaxItemLevelAboveLevel,
            sPlayerbotAIConfig.randomGearMaxLevel);

        // Phase 1: Scan and strip illegal / out-of-bracket worn items across all equipment slots
        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        {
            if (slot == EQUIPMENT_SLOT_BODY || slot == EQUIPMENT_SLOT_TABARD)
                continue;

            Item* worn = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!worn || !worn->GetProto())
                continue;

            ItemPrototype const* proto = worn->GetProto();
            bool illegal = false;

            if (proto->RequiredLevel > newLevel)
                illegal = true;
            else if (proto->ItemLevel > maxItemLevel)
                illegal = true;
            else if (bot->CanUseItem(worn) != EQUIP_ERR_OK)
                illegal = true;
            else if (TortoiseBots::GearBlacklistBlocks(sPlayerbotAIConfig.randomGearBlacklist, proto->ItemId))
                illegal = true;
            else if (newLevel < oldLevel)
            {
                // Head & Shoulders downscale: low levels (1-19) have no canonical shoulder/head items
                if ((slot == EQUIPMENT_SLOT_HEAD || slot == EQUIPMENT_SLOT_SHOULDERS) && newLevel < 20)
                    illegal = true;
                // Trinkets downscale: sub-30 characters rarely have valid trinkets in candidate pool
                else if ((slot == EQUIPMENT_SLOT_TRINKET1 || slot == EQUIPMENT_SLOT_TRINKET2) && newLevel < 30)
                    illegal = true;
                // Neck downscale: sub-20 characters have virtually no neck items
                else if (slot == EQUIPMENT_SLOT_NECK && newLevel < 20)
                    illegal = true;
            }

            if (illegal)
            {
                if (isOwned)
                {
                    ItemPosCountVec dest;
                    if (bot->CanStoreItem(NULL_BAG, NULL_SLOT, dest, worn, false) == EQUIP_ERR_OK)
                    {
                        uint8 bag = worn->GetBagSlot();
                        uint8 wornSlot = worn->GetSlot();
                        bot->RemoveItem(bag, wornSlot, true);
                        bot->StoreItem(dest, worn, true);
                    }
                    else
                    {
                        // Bags full: auto-unequip safely
                        bot->AutoUnequipItemFromSlot(slot, false);
                    }
                }
                else
                {
                    // Free bot: destroy to prevent lingering illegal items
                    bot->DestroyItem(INVENTORY_SLOT_BAG_0, slot, true);
                }
            }
        }

        // Phase 2: Reconcile Main-Hand 2H weapon vs Off-Hand
        Item* mhItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
        Item* ohItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
        if (mhItem && mhItem->GetProto() && mhItem->GetProto()->InventoryType == INVTYPE_2HWEAPON && ohItem)
        {
            if (isOwned)
            {
                ItemPosCountVec dest;
                if (bot->CanStoreItem(NULL_BAG, NULL_SLOT, dest, ohItem, false) == EQUIP_ERR_OK)
                {
                    uint8 bag = ohItem->GetBagSlot();
                    uint8 wornSlot = ohItem->GetSlot();
                    bot->RemoveItem(bag, wornSlot, true);
                    bot->StoreItem(dest, ohItem, true);
                }
                else
                {
                    bot->AutoUnequipItemFromSlot(EQUIPMENT_SLOT_OFFHAND, false);
                }
            }
            else
            {
                bot->DestroyItem(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND, true);
            }
        }

        // Phase 3: Purge unusable and out-of-bracket bag items for free bots
        if (!isOwned)
        {
            for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
            {
                Bag* bagObj = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
                if (bagObj)
                {
                    for (uint8 s = 0; s < bagObj->GetBagSize(); ++s)
                    {
                        Item* it = bagObj->GetItemByPos(s);
                        if (it && it->GetProto())
                        {
                            uint32 itemId = it->GetProto()->ItemId;
                            if (it->GetProto()->Class == ITEM_CLASS_CONTAINER || it->GetProto()->Class == ITEM_CLASS_KEY ||
                                itemId == 6948 || itemId == 5060)
                                continue;

                            if (it->GetProto()->RequiredLevel > newLevel ||
                                it->GetProto()->ItemLevel > maxItemLevel ||
                                bot->CanUseItem(it) != EQUIP_ERR_OK)
                            {
                                bot->DestroyItem(bag, s, true);
                            }
                        }
                    }
                }
            }
            for (uint8 s = INVENTORY_SLOT_ITEM_START; s < INVENTORY_SLOT_ITEM_END; ++s)
            {
                Item* it = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, s);
                if (it && it->GetProto())
                {
                    uint32 itemId = it->GetProto()->ItemId;
                    if (it->GetProto()->Class == ITEM_CLASS_CONTAINER || it->GetProto()->Class == ITEM_CLASS_KEY ||
                        itemId == 6948 || itemId == 5060)
                        continue;

                    if (it->GetProto()->RequiredLevel > newLevel ||
                        it->GetProto()->ItemLevel > maxItemLevel ||
                        bot->CanUseItem(it) != EQUIP_ERR_OK)
                    {
                        bot->DestroyItem(INVENTORY_SLOT_BAG_0, s, true);
                    }
                }
            }
        }

        // Phase 4: Invoke Authoritative Gearing
        if (isOwned)
        {
            factory.AutogearOwned(sPlayerbotAIConfig.ownedBotAutogearQualityCap, sPlayerbotAIConfig.ownedBotAutogearIlvlCap);
        }
        else
        {
            factory.UsePoolGearCap();
            factory.MakeComplete(true);
        }

        // Phase 5: Ensure gear in each eligible gear slot of the current level (Universal Backstop)
        uint32 specId = sRandomItemMgr.GetPlayerSpecId(bot);
        if (!specId)
            specId = sRandomItemMgr.GetFallbackSpecId(bot->GetClass());

        PlayerInfo const* pInfo = sObjectMgr.GetPlayerInfo(bot->GetRace(), bot->GetClass());

        auto TryEquipCandidate = [&](uint8 sSlot, uint32 candId) -> bool
        {
            if (!candId)
                return false;

            if (sRandomItemMgr.IsForbiddenBotGear(candId))
                return false;

            ItemPrototype const* proto = sObjectMgr.GetItemPrototype(candId);
            if (!proto)
                return false;

            if (proto->RequiredLevel > newLevel || proto->ItemLevel > maxItemLevel)
                return false;

            if (proto->Class == ITEM_CLASS_ARMOR && !sRandomItemMgr.ShouldEquipArmorForSpec(bot->GetClass(), uint8(specId), proto))
                return false;

            if (bot->CanUseItem(proto) != EQUIP_ERR_OK)
                return false;

            if (sSlot == EQUIPMENT_SLOT_FINGER2)
            {
                Item* f1 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_FINGER1);
                if (f1 && f1->GetEntry() == candId && (proto->Flags & 0x80000 /* ITEM_FLAG_UNIQUE_EQUIPPED */))
                    return false;
            }
            else if (sSlot == EQUIPMENT_SLOT_TRINKET2)
            {
                Item* t1 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_TRINKET1);
                if (t1 && t1->GetEntry() == candId && (proto->Flags & 0x80000 /* ITEM_FLAG_UNIQUE_EQUIPPED */))
                    return false;
            }

            uint16 eDest = 0;
            if (RandomBotFacade::CanEquipUnseenItem(bot, sSlot, eDest, candId) == EQUIP_ERR_OK)
            {
                Item* pItem = bot->EquipNewItem(eDest, candId, true);
                if (pItem)
                {
                    pItem->SetOwnerGuid(bot->GetObjectGuid());
                    return true;
                }
            }
            return false;
        };

        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        {
            if (slot == EQUIPMENT_SLOT_BODY || slot == EQUIPMENT_SLOT_TABARD)
                continue;

            // Slot already equipped
            if (bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot) != nullptr)
                continue;

            // Level gates for specific slots
            if ((slot == EQUIPMENT_SLOT_HEAD || slot == EQUIPMENT_SLOT_SHOULDERS || slot == EQUIPMENT_SLOT_NECK) && newLevel < 20)
                continue;
            if ((slot == EQUIPMENT_SLOT_TRINKET1 || slot == EQUIPMENT_SLOT_TRINKET2) && newLevel < 30)
                continue;
            if ((slot == EQUIPMENT_SLOT_FINGER1 || slot == EQUIPMENT_SLOT_FINGER2) && newLevel < 10)
                continue;
            if ((slot == EQUIPMENT_SLOT_WAIST || slot == EQUIPMENT_SLOT_HANDS || slot == EQUIPMENT_SLOT_WRISTS || slot == EQUIPMENT_SLOT_BACK) && newLevel < 5)
                continue;

            if (slot == EQUIPMENT_SLOT_OFFHAND)
            {
                Item* mh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
                if (mh && mh->GetProto() && mh->GetProto()->InventoryType == INVTYPE_2HWEAPON)
                    continue;
                if (bot->GetClass() != CLASS_ROGUE && bot->GetClass() != CLASS_WARRIOR &&
                    bot->GetClass() != CLASS_PALADIN && bot->GetClass() != CLASS_SHAMAN &&
                    bot->GetClass() != CLASS_HUNTER && bot->GetClass() != CLASS_MAGE &&
                    bot->GetClass() != CLASS_PRIEST && bot->GetClass() != CLASS_WARLOCK &&
                    bot->GetClass() != CLASS_DRUID)
                    continue;
            }

            if (slot == EQUIPMENT_SLOT_RANGED)
            {
                if (bot->GetClass() != CLASS_HUNTER && bot->GetClass() != CLASS_ROGUE &&
                    bot->GetClass() != CLASS_WARRIOR && bot->GetClass() != CLASS_MAGE &&
                    bot->GetClass() != CLASS_PRIEST && bot->GetClass() != CLASS_WARLOCK)
                    continue;
                if ((bot->GetClass() == CLASS_MAGE || bot->GetClass() == CLASS_PRIEST || bot->GetClass() == CLASS_WARLOCK) && newLevel < 10)
                    continue;
            }

            bool slotFilled = false;

            // Tier 1: Canonical starter items from playercreateinfo_item
            if (pInfo)
            {
                for (auto const& cItem : pInfo->item)
                {
                    if (TryEquipCandidate(slot, cItem.item_id))
                    {
                        slotFilled = true;
                        break;
                    }
                }
            }

            // Tier 2: Search candidate pool for spec and level
            if (!slotFilled)
            {
                for (uint32 q = ITEM_QUALITY_POOR; q <= ITEM_QUALITY_RARE && !slotFilled; ++q)
                {
                    RandomItemList qList = sRandomItemMgr.Query(newLevel, bot->GetClass(), uint8(specId), slot, q);
                    for (uint32 candId : qList)
                    {
                        if (TryEquipCandidate(slot, candId))
                        {
                            slotFilled = true;
                            break;
                        }
                    }
                }
            }

            // Tier 3: Universal slot item catalog backstop
            if (!slotFilled)
            {
                RandomItemList const& slotItems = sRandomItemMgr.GetSlotItemIds(slot);
                for (uint32 candId : slotItems)
                {
                    if (TryEquipCandidate(slot, candId))
                    {
                        slotFilled = true;
                        break;
                    }
                }
            }
        }

        // Phase 6: Unique-Equipped Deduplication (Finger1/Finger2, Trinket1/Trinket2)
        Item* r1 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_FINGER1);
        Item* r2 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_FINGER2);
        if (r1 && r2 && r1->GetProto() && r2->GetProto())
        {
            if (r1->GetProto()->ItemId == r2->GetProto()->ItemId && (r1->GetProto()->Flags & 0x80000 /* ITEM_FLAG_UNIQUE_EQUIPPED */))
            {
                if (isOwned)
                    bot->AutoUnequipItemFromSlot(EQUIPMENT_SLOT_FINGER2, false);
                else
                    bot->DestroyItem(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_FINGER2, true);
            }
        }

        Item* t1 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_TRINKET1);
        Item* t2 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_TRINKET2);
        if (t1 && t2 && t1->GetProto() && t2->GetProto())
        {
            if (t1->GetProto()->ItemId == t2->GetProto()->ItemId && (t1->GetProto()->Flags & 0x80000 /* ITEM_FLAG_UNIQUE_EQUIPPED */))
            {
                if (isOwned)
                    bot->AutoUnequipItemFromSlot(EQUIPMENT_SLOT_TRINKET2, false);
                else
                    bot->DestroyItem(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_TRINKET2, true);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 5. Consumables, Projectiles, Repair & Vitals
    // -------------------------------------------------------------------------
    if (!isOwned)
    {
        factory.EnsureStarterKit();
        factory.InitAmmo();
        factory.InitThrown();
        factory.AddFood();
        factory.AddConsumes();
        factory.AddBandages();
    }

    if (!bot->HasItemCount(6948, 1, true))
    {
        bot->StoreNewItemInBestSlots(6948, 1);
    }

    bot->DurabilityRepairAll(false, 0.0f);
    bot->SetHealth(bot->GetMaxHealth());
    if (bot->GetMaxPower(POWER_MANA) > 0)
        bot->SetPower(POWER_MANA, bot->GetMaxPower(POWER_MANA));
    else if (bot->GetMaxPower(POWER_ENERGY) > 0)
        bot->SetPower(POWER_ENERGY, bot->GetMaxPower(POWER_ENERGY));

    // -------------------------------------------------------------------------
    // 6. AI State Reset & Database Persistence
    // -------------------------------------------------------------------------
    if (ai->GetAiObjectContext())
    {
        TravelTarget* travelTarget = ai->GetAiObjectContext()->GetValue<TravelTarget*>("travel target")->Get();
        if (travelTarget)
        {
            sTravelMgr.SetNullTravelTarget(travelTarget);
            travelTarget->SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
            travelTarget->SetExpireIn(1000);
        }
    }

    ai->UpdateTalentSpec();
    ai->ResetStrategies();
    bot->SaveToDB();
#elif defined(HAVE_LEGACY_PLAYERBOTS)
    PlayerbotFactory factory(bot, newLevel);
    factory.Randomize(false, false);
#endif

    return true;
}

bool NativeTaskAdapter::AdjustBotLevel(Player* bot, uint8_t newLevel)
{
    if (!bot || !bot->IsInWorld() || !bot->GetSession() || bot->GetSession()->IsLogingOut())
        return false;

    // Check if bot is alive and in safe state
    if (!bot->IsAlive() || bot->IsInCombat() || bot->IsTaxiFlying() || bot->IsBeingTeleported() || bot->m_duel != nullptr)
        return false;

    uint8_t oldLevel = bot->GetLevel();
    if (oldLevel == newLevel)
        return true;

    // Core level update
    if (newLevel > oldLevel)
    {
        bot->GiveLevel(newLevel);
    }
    else
    {
        bot->SetLevel(newLevel);
        bot->InitStatsForLevel(false);
        bot->SetUInt32Value(PLAYER_XP, 0);
        bot->SetUInt32Value(PLAYER_NEXT_LEVEL_XP, sObjectMgr.GetXPForLevel(newLevel));
    }

    // Authoritative equipment, skills, talents, spells, mounts reconciliation
    if (!ReconcileBotEquipmentAndState(bot, oldLevel, newLevel))
        return false;

    // If level is demoted or under 10, ensure safety of homebind location
    if (PopulationPolicy::Instance().IsHomebindSyncEnabled() && newLevel < 10)
    {
        uint8_t race = bot->GetRace();
        uint32 safeMap = 0;
        float safeX = 0.0f, safeY = 0.0f, safeZ = 0.0f, safeO = 0.0f;
        uint32 safeZone = 0;
        switch (race)
        {
            case RACE_HIGH_ELF: safeMap = 0; safeX = 3322.0f; safeY = -2448.0f; safeZ = 107.2f; safeO = 3.47f; safeZone = 5225; break;
            case RACE_GOBLIN:   safeMap = 1; safeX = 326.81f; safeY = -4706.65f; safeZ = 15.37f; safeO = 4.16f; safeZone = 14;   break;
            case RACE_HUMAN:    safeMap = 0; safeX = -8949.9f; safeY = -132.5f; safeZ = 83.5f; safeO = 0.0f; safeZone = 12;   break;
            case RACE_DWARF:
            case RACE_GNOME:    safeMap = 0; safeX = -6240.3f; safeY = 331.0f; safeZ = 382.8f; safeO = 6.17f; safeZone = 1;    break;
            case RACE_NIGHTELF: safeMap = 1; safeX = 10311.3f; safeY = 832.5f; safeZ = 1326.4f; safeO = 5.69f; safeZone = 141;  break;
            case RACE_ORC:
            case RACE_TROLL:    safeMap = 1; safeX = -618.0f; safeY = -4251.0f; safeZ = 38.0f; safeO = 0.0f; safeZone = 14;   break;
            case RACE_TAUREN:   safeMap = 1; safeX = -2917.6f; safeY = -258.0f; safeZ = 52.9f; safeO = 0.0f; safeZone = 215;  break;
            case RACE_UNDEAD:   safeMap = 0; safeX = 1676.7f; safeY = 1678.3f; safeZ = 121.7f; safeO = 2.71f; safeZone = 85;   break;
            default: break;
        }
        if (safeZone != 0)
        {
            uint16 currentBindZone = bot->GetHomeBindAreaId();
            if (currentBindZone != safeZone)
            {
                bot->SetHomebindToLocation(WorldLocation(safeMap, safeX, safeY, safeZ, safeO), safeZone);
            }
        }
    }

    return true;
}

bool NativeTaskAdapter::ResolveTeleportLocation(const std::string& input, TeleportDestinationConfig& outDest)
{
    size_t first = input.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return false;
    size_t last = input.find_last_not_of(" \t\r\n");
    std::string token = input.substr(first, (last - first + 1));
    if (token.empty())
        return false;

    // 1. First, try parsing as raw numbers: "mapId x y z [o]"
    {
        std::istringstream iss(token);
        uint32_t mapId = 0;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (iss >> mapId >> x >> y >> z)
        {
            float o = 0.0f;
            iss >> o;
            outDest.mapId = mapId;
            outDest.x = x;
            outDest.y = y;
            outDest.z = z;
            outDest.o = o;
            outDest.name = token;
            return true;
        }
    }

    // 2. Try looking up in core's game_tele store via sObjectMgr.GetGameTele(name)
#if !defined(TEST_DOUBLES_MODE)
    const GameTele* tele = sObjectMgr.GetGameTele(token);
    if (tele)
    {
        outDest.mapId = tele->mapId;
        outDest.x = tele->x;
        outDest.y = tele->y;
        outDest.z = tele->z;
        outDest.o = tele->o;
        outDest.name = tele->name;
        return true;
    }

    // Normalized match: strip apostrophes, hyphens, and spaces (e.g. "gromgol" -> "Grom'golBaseCamp")
    std::string cleanQuery = token;
    cleanQuery.erase(std::remove_if(cleanQuery.begin(), cleanQuery.end(), [](char c) {
        return c == '\'' || c == '-' || c == ' ' || c == '_';
    }), cleanQuery.end());
    std::transform(cleanQuery.begin(), cleanQuery.end(), cleanQuery.begin(), ::tolower);

    const auto& teleMap = sObjectMgr.GetGameTeleMap();
    for (const auto& pair : teleMap)
    {
        std::string candClean = pair.second.name;
        candClean.erase(std::remove_if(candClean.begin(), candClean.end(), [](char c) {
            return c == '\'' || c == '-' || c == ' ' || c == '_';
        }), candClean.end());
        std::transform(candClean.begin(), candClean.end(), candClean.begin(), ::tolower);

        if (candClean == cleanQuery || candClean.find(cleanQuery) != std::string::npos || cleanQuery.find(candClean) != std::string::npos)
        {
            outDest.mapId = pair.second.mapId;
            outDest.x = pair.second.x;
            outDest.y = pair.second.y;
            outDest.z = pair.second.z;
            outDest.o = pair.second.o;
            outDest.name = pair.second.name;
            return true;
        }
    }
#else
    outDest.mapId = 0;
    outDest.x = 0.0f;
    outDest.y = 0.0f;
    outDest.z = 0.0f;
    outDest.o = 0.0f;
    outDest.name = token;
    return true;
#endif

    return false;
}

std::vector<TeleportDestinationConfig> NativeTaskAdapter::ParseTeleportLocationPool(const std::string& commaSeparated)
{
    std::vector<TeleportDestinationConfig> pool;
    std::istringstream ss(commaSeparated);
    std::string token;
    while (std::getline(ss, token, ','))
    {
        TeleportDestinationConfig dest;
        if (ResolveTeleportLocation(token, dest))
            pool.push_back(dest);
    }
    return pool;
}

bool NativeTaskAdapter::TeleportBotToLevelZone(Player* bot, uint8_t newLevel, uint8_t teamId)
{
    if (!bot || !bot->IsInWorld())
        return false;

    // Check if bot is busy/in combat/on taxi/in BG. If not safe right now, defer to pending queue
    if (!IsBotSafeForDispersal(bot))
    {
        std::lock_guard<std::mutex> lock(s_pendingTeleportsMutex);
        PendingTeleportRequest req;
        req.botGuid = bot->GetObjectGuid();
        req.targetType = PendingTeleportRequest::TargetType::Zone;
        req.newLevel = newLevel;
        req.teamId = teamId;
        req.enqueuedAt = static_cast<uint32_t>(time(nullptr));
        s_pendingTeleports[bot->GetObjectGuid()] = req;
        return true;
    }

    // Anti-thrashing / backoff check
    if (!CanPerformRelocation(bot))
        return false;

    // Clear active movement generators to stop bot running on old path
    if (bot->GetMotionMaster())
        bot->GetMotionMaster()->Clear(false);

    if (bot->IsMounted())
        bot->Unmount();

    // Item durability maintenance and vital stat replenishment upon teleportation
    bot->DurabilityRepairAll(false, 0.0f);
    bot->SetHealth(bot->GetMaxHealth());
    if (bot->GetMaxPower(POWER_MANA) > 0)
        bot->SetPower(POWER_MANA, bot->GetMaxPower(POWER_MANA));
    else if (bot->GetMaxPower(POWER_ENERGY) > 0)
        bot->SetPower(POWER_ENERGY, bot->GetMaxPower(POWER_ENERGY));

#if defined(HAVE_TORTOISEBOTS)
    PlayerbotAI* ai = PlayerbotAIStorage::Instance().GetAI(bot);
    if (ai)
    {
        // Expire any stale travel target pointing to old zone/continent
        if (ai->GetAiObjectContext())
        {
            TravelTarget* travelTarget = ai->GetAiObjectContext()->GetValue<TravelTarget*>("travel target")->Get();
            if (travelTarget)
            {
                sTravelMgr.SetNullTravelTarget(travelTarget);
                travelTarget->SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
                travelTarget->SetExpireIn(1000);
            }
        }
        // AI reset and strategy renewal for open-world outdoor activities (World-to-World or City-to-World)
        ai->Reset(true);
        ai->ResetStrategies();
        ai->ChangeStrategy("-rpg,-rpg quest,-rpg vendor,-rpg explore,-rpg maintenance,-rpg craft,-rpg guild", BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy("+travel,+grind", BotState::BOT_STATE_NON_COMBAT);
        ai->DoSpecificAction("choose travel target", Event(), true);
    }
#elif defined(HAVE_LEGACY_PLAYERBOTS)
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (ai)
    {
        ai->ChangeStrategy("-rpg", BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy("+travel,+grind", BotState::BOT_STATE_NON_COMBAT);
        ai->DoSpecificAction("choose travel target", Event(), true);
    }
#endif

    if (teamId > 1)
        return false;

    uint32_t targetMapId = 0;
    float landingX = 0.0f;
    float landingY = 0.0f;
    float landingZ = 0.0f;
    float landingO = 0.0f;
    uint32_t targetZoneId = 0;
    bool destFound = false;
    bool destHasInn = true;

    // Racial starter zone awareness for level 1-9 (bracket 0)
    if (newLevel < 10)
    {
        uint8_t race = bot->GetRace();
        const auto& starterPool = PopulationPolicy::Instance().GetStarterLocationPool(race);
        if (!starterPool.empty())
        {
            const auto& picked = starterPool[rand() % starterPool.size()];
            targetMapId = picked.mapId;
            landingX = picked.x;
            landingY = picked.y;
            landingZ = picked.z;
            landingO = picked.o;
            destFound = true;
        }
        else
        {
            TeleportZoneDestination racialDest{0, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1, "", true};
            bool hasRacialDest = true;

            switch (race)
            {
                case RACE_HIGH_ELF: // High Elf (Turtle WoW) - Thalassian Highlands / Alah'Thalas
                    racialDest = { 0, 3322.0f, -2448.0f, 107.2f, 3.47f, 5225, 6, "Alah'Thalas (Thalassian Highlands)", true };
                    break;
                case RACE_GOBLIN: // Goblin (Turtle WoW) - Razor Hill (mainland safe destination to prevent Blackstone Island bot-trap)
                    racialDest = { 1, 326.81f, -4706.65f, 15.37f, 4.16f, 14, 6, "Razor Hill Barracks & Inn", true };
                    break;
                case RACE_HUMAN: // Human - Northshire Valley
                    racialDest = { 0, -8949.9f, -132.5f, 83.5f, 0.0f, 12, 6, "Northshire Valley Abbey", true };
                    break;
                case RACE_DWARF: // Dwarf / Gnome - Coldridge Valley
                case RACE_GNOME:
                    racialDest = { 0, -6240.3f, 331.0f, 382.8f, 6.17f, 1, 6, "Coldridge Valley Anvilmar", true };
                    break;
                case RACE_NIGHTELF: // Night Elf - Shadowglen
                    racialDest = { 1, 10311.3f, 832.5f, 1326.4f, 5.69f, 141, 6, "Shadowglen Aldrassil", true };
                    break;
                case RACE_ORC: // Orc / Troll - Valley of Trials
                case RACE_TROLL:
                    racialDest = { 1, -618.0f, -4251.0f, 38.0f, 0.0f, 14, 6, "Valley of Trials Den", false };
                    break;
                case RACE_TAUREN: // Tauren - Red Cloud Mesa
                    racialDest = { 1, -2917.6f, -258.0f, 52.9f, 0.0f, 215, 6, "Camp Narache", false };
                    break;
                case RACE_UNDEAD: // Undead - Deathknell
                    racialDest = { 0, 1676.7f, 1678.3f, 121.7f, 2.71f, 85, 6, "Deathknell Tavern", true };
                    break;
                default:
                    hasRacialDest = false;
                    break;
            }

            if (hasRacialDest)
            {
                targetMapId = racialDest.mapId;
                landingX = racialDest.x;
                landingY = racialDest.y;
                landingZ = racialDest.z;
                landingO = racialDest.o;
                targetZoneId = racialDest.zoneId;
                destHasInn = racialDest.hasInn;
                destFound = true;
            }
        }
    }

    if (!destFound)
    {
        size_t zoneIndex = newLevel < 10 ? 0 : std::min<size_t>(newLevel / 10, 6);
        const auto& rangePool = PopulationPolicy::Instance().GetRangeLocationPool(teamId, zoneIndex);
        if (!rangePool.empty())
        {
            const auto& picked = rangePool[rand() % rangePool.size()];
            targetMapId = picked.mapId;
            landingX = picked.x;
            landingY = picked.y;
            landingZ = picked.z;
            landingO = picked.o;
            destFound = true;
        }
        else
        {
            const auto& hardcodedPool = (teamId == 0) ? s_AllianceBracketZones[zoneIndex] : s_HordeBracketZones[zoneIndex];
            if (!hardcodedPool.empty())
            {
                TeleportZoneDestination dest;
                if (PopulationPolicy::Instance().IsUseWeightedPriorities())
                {
                    const auto* pDest = PickWeightedDestination(hardcodedPool);
                    dest = pDest ? *pDest : hardcodedPool[rand() % hardcodedPool.size()];
                }
                else
                {
                    dest = hardcodedPool[rand() % hardcodedPool.size()];
                }

                targetMapId = dest.mapId;
                landingX = dest.x;
                landingY = dest.y;
                landingZ = dest.z;
                landingO = dest.o;
                targetZoneId = dest.zoneId;
                destHasInn = dest.hasInn;
                destFound = true;
            }
        }
    }

    if (destFound)
    {
        float floorZ = SampleFloorHeight(targetMapId, landingX, landingY, landingZ, 25.0f);
        bot->TeleportTo(targetMapId, landingX, landingY, floorZ, landingO);
        RegisterArrivalFloor(bot, targetMapId, landingX, landingY, floorZ,
                             PopulationPolicy::Instance().GetArrivalHoldDurationMs());

        // Dynamic homebind synchronization to ensure bots hearth/respawn in level-appropriate inns
        if (PopulationPolicy::Instance().IsHomebindSyncEnabled() && destHasInn)
        {
            if (targetZoneId == 0)
                targetZoneId = sTerrainMgr.GetZoneId(targetMapId, landingX, landingY, floorZ);

            bot->SetHomebindToLocation(WorldLocation(targetMapId, landingX, landingY, floorZ, landingO), targetZoneId);
        }

        RecordRelocation(bot);
        return true;
    }

    return false;
}

bool NativeTaskAdapter::TeleportBotToCity(Player* bot, CityId cityId)
{
    if (!bot || !bot->IsInWorld())
        return false;

    if (!IsBotSafeForDispersal(bot))
    {
        std::lock_guard<std::mutex> lock(s_pendingTeleportsMutex);
        PendingTeleportRequest req;
        req.botGuid = bot->GetObjectGuid();
        req.targetType = PendingTeleportRequest::TargetType::City;
        req.cityId = cityId;
        req.enqueuedAt = static_cast<uint32_t>(time(nullptr));
        s_pendingTeleports[bot->GetObjectGuid()] = req;
        return true;
    }

    if (!CanPerformRelocation(bot))
        return false;

    uint64_t reqId = 0;
    uint32_t minDwell = PopulationPolicy::Instance().GetCityMinDwellDurationMs();
    uint32_t maxDwell = PopulationPolicy::Instance().GetCityMaxDwellDurationMs();
    TaskAdmissionResult res = RequestCityVisit(bot, cityId, minDwell, maxDwell, TransitMode::Teleport, 0, reqId);
    if (res == TaskAdmissionResult::Accepted)
    {
        RecordRelocation(bot);
        return true;
    }
    return false;
}

bool NativeTaskAdapter::IsInStarterValley(Player* bot)
{
    if (!bot || !bot->IsInWorld())
        return false;

    uint32_t mapId = bot->GetMapId();
    float bx = bot->GetPositionX();
    float by = bot->GetPositionY();
    float bz = bot->GetPositionZ();

    for (size_t i = 0; i < s_NumStartingAreas; ++i)
    {
        const auto& area = s_StartingAreas[i];
        if (mapId != area.mapId)
            continue;

        float dx = bx - area.cx;
        float dy = by - area.cy;
        float dz = bz - area.cz;
        if (dx * dx + dy * dy + dz * dz <= area.radius * area.radius)
            return true;
    }
    return false;
}

bool NativeTaskAdapter::IsOnWrongMap(Player* bot)
{
    if (!bot || !bot->IsInWorld())
        return false;

    if (bot->GetMap() && (bot->GetMap()->IsDungeon() || bot->GetMap()->IsBattleGround() || bot->GetMap()->IsRaid()))
        return false;

    uint32_t mapId = bot->GetMapId();
    // Valid open-world / recognized maps:
    // 0 = Eastern Kingdoms, 1 = Kalimdor, 369 = Deeprun Tram,
    // 26 = Blood Ring Arena, 27 = Sunnyglade Valley,
    // 813/815/816 = Custom Turtle content instances/islands
    if (mapId == 0 || mapId == 1 || mapId == 369 || mapId == 26 || mapId == 27 ||
        mapId == 813 || mapId == 815 || mapId == 816)
        return false;

    return true;
}

bool NativeTaskAdapter::IsBotSafeForDispersal(Player* bot)
{
    if (!bot || !bot->IsInWorld() || !bot->IsAlive())
        return false;

    if (bot->IsInCombat() || bot->IsBeingTeleported() || bot->IsTaxiFlying() || bot->m_duel != nullptr)
        return false;

    if (bot->InBattleGround() || bot->InBattleGroundQueue())
        return false;

    if (bot->GetMap() && (bot->GetMap()->IsDungeon() || bot->GetMap()->IsRaid() || bot->GetMap()->IsBattleGround()))
        return false;

    if (!IsFreeBot(bot))
        return false;

    if (bot->GetSession() && bot->GetSession()->IsLogingOut())
        return false;

    return true;
}

} // namespace BotLevelBrackets
