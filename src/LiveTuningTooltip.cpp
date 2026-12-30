// The server multiplies power damage by the live tuning variable ePTV_PowerDamagePVE, but the client's tooltip code
// (DamageStats::DamageStats) only multiplies by PowerPrototype::DamageTuningScore, so tuned powers show the untuned
// number. This hook scales that score by the live value for the duration of the DamageStats constructor and restores
// it afterwards, so nothing else sees a changed prototype. Values come from the live tuning data the server sends.
#include "LiveTuningTooltip.h"

#include <cmath>
#include <cstdint>
#include <mutex>
#include <set>

#include "windows.h"

namespace Tbue::LiveTuningTooltip
{

namespace
{

// RVAs in the 1.52.0.1700 executable (image base 0x140000000).
constexpr uint64_t kDamageStatsCtor = 0x187A020;        // DamageStats::DamageStats(props, bool, TimeSpan, TimeSpan, ref, entity, game)
constexpr uint64_t kGetPrototype = 0x158E290;           // (prototype map, const PrototypeDataRef*) -> Prototype*
constexpr uint64_t kCastToPower = 0x13EBF00;            // Prototype* -> PowerPrototype* (null if not a power)
constexpr uint64_t kGetLivePowerTuningVar = 0x15899E0;  // LiveTuningManager::GetLivePowerTuningVar(const PowerPrototype&, var)
constexpr uint64_t kGameDatabasePtr = 0x2C5C0E8;        // GameDatabase singleton pointer
constexpr uint32_t kPrototypeMapOffset = 0x380;         // GameDatabase -> prototype map
constexpr uint32_t kDamageTuningScoreOffset = 0x320;    // PowerPrototype::DamageTuningScore (float)
constexpr int32_t kPowerDamagePVE = 1;                  // PowerTuningVar::ePTV_PowerDamagePVE
constexpr int32_t kPowerDamagePVP = 2;                  // PowerTuningVar::ePTV_PowerDamagePVP
constexpr uint64_t kContainsPvPMatch = 0x1734DA0;       // Region::ContainsPvPMatch() (what the server checks to pick PVP vs PVE)
constexpr uint32_t kEntityRegionOffset = 0x4C0;         // WorldEntity -> RegionLocation, whose first member is the Region*

constexpr uint8_t kCtorStart[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x50, 0x10, 0x48, 0x89, 0x48, 0x08, 0x55 };
constexpr uint8_t kScoreLoad[] = { 0xF3, 0x44, 0x0F, 0x10, 0x8F, 0x20, 0x03, 0x00, 0x00 };  // movss xmm9, [rdi+320h]
constexpr uint64_t kScoreLoadRva = 0x187A1A5;
constexpr uint8_t kPvPCheckStart[] = { 0x40, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x81, 0xD8, 0x11, 0x00 };  // push rdi; sub rsp,30h; mov rax,[rcx+11D8h]

using DamageStatsCtorFn = void*(void* self, const void* props, bool overTime, const void* t1, const void* t2,
                                    const uint64_t* powerRef, const void* entity, const void* game);
using GetPrototypeFn = void* (*)(void* map, const void* ref);
using CastToPowerFn = void* (*)(void* prototype);
using GetLiveVarFn = float (*)(const void* power, int32_t var);
using ContainsPvPMatchFn = bool (*)(void* region);

DamageStatsCtorFn* g_original = nullptr;
GetPrototypeFn g_getPrototype = nullptr;
CastToPowerFn g_castToPower = nullptr;
GetLiveVarFn g_getLiveVar = nullptr;
ContainsPvPMatchFn g_containsPvPMatch = nullptr;
uint8_t* g_base = nullptr;

std::recursive_mutex s_mutex;  // the constructor may ask for another power inside
int s_logged = 0;
std::set<uint64_t> s_seen;

// One line per tuned power, so the log shows what the hook changed.
void LogTuned(uint64_t ref, float live)
{
    if (s_logged >= 200 || !s_seen.insert(ref).second)
        return;

    s_logged++;
    Log("tooltip: power %llu damage x%.4f", static_cast<unsigned long long>(ref), live);
}

void* DamageStatsCtor(void* self, const void* props, bool overTime, const void* t1, const void* t2,
                      const uint64_t* powerRef, const void* entity, const void* game)
{
    float* score = nullptr;
    float original = 0.0f;
    std::unique_lock<std::recursive_mutex> lock(s_mutex, std::defer_lock);  // held while the score is changed

    if (powerRef && *powerRef != 0)
    {
        uint8_t* database = *reinterpret_cast<uint8_t**>(g_base + kGameDatabasePtr);
        void* map = database ? *reinterpret_cast<void**>(database + kPrototypeMapOffset) : nullptr;
        void* prototype = map ? g_getPrototype(map, powerRef) : nullptr;
        void* power = prototype ? g_castToPower(prototype) : nullptr;

        if (power)
        {
            // Same choice the server makes: the PvP value inside a PvP match, the PvE value everywhere else.
            int32_t var = kPowerDamagePVE;
            if (entity)
            {
                void* region = *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(entity) + kEntityRegionOffset);
                if (region && g_containsPvPMatch(region))
                    var = kPowerDamagePVP;
            }

            float live = g_getLiveVar(power, var);
            if (std::isfinite(live) && live > 0.0f && live != 1.0f)
            {
                lock.lock();
                score = reinterpret_cast<float*>(static_cast<uint8_t*>(power) + kDamageTuningScoreOffset);
                original = *score;
                *score = original * live;
                LogTuned(*powerRef, live);
            }
        }
    }

    if (!score)
        return g_original(self, props, overTime, t1, t2, powerRef, entity, game);

    void* result = g_original(self, props, overTime, t1, t2, powerRef, entity, game);
    *score = original;
    return result;
}

}  // namespace

void Setup(Feature& feature)
{
    // A different build of the game: leave it alone.
    if (!feature.Expect(kDamageStatsCtor, kCtorStart, sizeof(kCtorStart)) || !feature.Expect(kScoreLoadRva, kScoreLoad, sizeof(kScoreLoad)) ||
        !feature.Expect(kContainsPvPMatch, kPvPCheckStart, sizeof(kPvPCheckStart)))
        return;

    g_base = static_cast<uint8_t*>(static_cast<void*>(GetModuleHandleW(nullptr)));
    g_containsPvPMatch = reinterpret_cast<ContainsPvPMatchFn>(Api()->GetPointer(kContainsPvPMatch));
    g_getPrototype = reinterpret_cast<GetPrototypeFn>(Api()->GetPointer(kGetPrototype));
    g_castToPower = reinterpret_cast<CastToPowerFn>(Api()->GetPointer(kCastToPower));
    g_getLiveVar = reinterpret_cast<GetLiveVarFn>(Api()->GetPointer(kGetLivePowerTuningVar));

    feature.Hook(Api()->GetPointer(kDamageStatsCtor), &DamageStatsCtor, &g_original);
}

}  // namespace Tbue::LiveTuningTooltip
