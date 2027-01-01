// Tbue plugin for Jarvis (client 1.52.0.1700): DPS meter, movable panels, loot filter, buff list, cursor size, costume closet,
// five difficulty tiers, live tuning in power tooltips, no stuck resources or cooldowns after a refused power, a guard against injected DLLs, and crash reports. All hooks are made inside JarvisPlugin_Init, and the plugin starts no threads.

#include <cstring>

#include "windows.h"

#include "CrashReport.h"
#include "DifficultyTiers.h"
#include "DllGuard.h"
#include "Feature.h"
#include "Hitching.h"
#include "LiveTuningTooltip.h"
#include "MasterUI.h"
#include "PluginApi.h"
#include "PowerDesync.h"
#include "ShaderCache.h"

namespace
{

constexpr const char* kVersion = "1.0.0";

Tbue::Feature s_crash("crash reports");
Tbue::Feature s_guard("DLL guard");
Tbue::Feature s_tooltip("live tuning in tooltips");
Tbue::Feature s_desync("stuck resources and cooldowns");
Tbue::Feature s_hitch("fewer short freezes");
Tbue::Feature s_shaders("shader cache");
Tbue::Feature s_tiers("five difficulty tiers");
Tbue::Feature s_tierRegions("difficulty tiers in regions");
Tbue::Feature s_core("meter, panels and chat commands");
Tbue::Feature s_loot("loot filter");
Tbue::Feature s_buffs("buff list");
Tbue::Feature s_cursor("cursor size");
Tbue::Feature s_closet("costume closet");
Tbue::Feature s_craft("crafting amount");
Tbue::Feature s_run("commands that run on a click");
Tbue::Feature s_sort("bag sorting");
Tbue::Feature s_bulk("sell all and donate all");
Tbue::Feature s_compare("item comparison colours");

Tbue::Feature* const s_features[] = { &s_crash, &s_guard, &s_tooltip, &s_desync, &s_hitch, &s_shaders, &s_tiers, &s_tierRegions, &s_core, &s_loot, &s_buffs, &s_cursor, &s_closet, &s_craft, &s_run, &s_sort, &s_bulk, &s_compare };

}  // namespace

extern "C" __declspec(dllexport) Jarvis::PluginInitResult JarvisPlugin_Init(Jarvis::PluginInitData* initData)
{
    using namespace Tbue;

    if (!initData || !initData->api)
        return Jarvis::ePIR_GenericFailure;

    if (initData->apiVersion != Jarvis::kCurrentApiVersion)
        return Jarvis::ePIR_IncompatibleApiVersion;

    if (std::strcmp(initData->gameVersion, "1.52.0.1700") != 0)
        return Jarvis::ePIR_IncompatibleGameVersion;

    if (initData->metadata)
    {
        strcpy_s(initData->metadata->name, "Tbue");
        strcpy_s(initData->metadata->version, kVersion);
        strcpy_s(initData->metadata->developer, "mtzimas92");
        static constexpr char description[] =
            "DPS meter (/dps), movable panels (/ui), loot filter (/lootfilter), mouse cursor (/cursor), buff list (/buffs), costume closet (/closet), command list (F6), five difficulty tiers, live tuning in power tooltips, stuck resource fix, DLL guard.";
        static_assert(sizeof(description) <= sizeof(initData->metadata->description), "too long: the game would close at startup");
        strcpy_s(initData->metadata->description, description);
    }

    SetApi(initData->api);
    Log("Tbue plugin %s, client %s", kVersion, initData->gameVersion);

    CrashReport::Setup(s_crash);
    DllGuard::Setup(s_guard, kVersion);
    LiveTuningTooltip::Setup(s_tooltip);
    PowerDesync::Setup(s_desync);
    Hitching::Setup(s_hitch);
    ShaderCache::Setup(s_shaders);
    DifficultyTiers::Setup(s_tiers);
    DifficultyTiers::SetupRegions(s_tierRegions, s_tiers);
    MasterUI::SetupCore(s_core);

    // The other parts draw and take commands through the core.
    if (s_core.IsOn())
    {
        MasterUI::SetupLootFilter(s_loot);
        MasterUI::SetupBuffList(s_buffs);
        MasterUI::SetupCursor(s_cursor);
        MasterUI::SetupCloset(s_closet);
        MasterUI::SetupCraft(s_craft);
        MasterUI::SetupRun(s_run);
        MasterUI::SetupSort(s_sort);
        MasterUI::SetupBulk(s_bulk);
        MasterUI::SetupCompare(s_compare);
    }
    else
    {
        s_loot.Fail("needs the meter and panels");
        s_buffs.Fail("needs the meter and panels");
        s_cursor.Fail("needs the meter and panels");
        s_closet.Fail("needs the meter and panels");
        s_craft.Fail("needs the meter and panels");
        s_run.Fail("needs the meter and panels");
        s_sort.Fail("needs the meter and panels");
        s_bulk.Fail("needs the meter and panels");
        s_compare.Fail("needs the meter and panels");
    }

    for (Feature* feature : s_features)
        feature->Queue();

    MasterUI::SwitchOff(!s_loot.IsOn(), !s_cursor.IsOn());

    if (!initData->api->ApplyQueued())
    {
        Log("Jarvis could not enable the hooks, everything is off");
        bool removed = true;
        for (Feature* feature : s_features)
            removed = feature->Remove() && removed;

        // An error makes Jarvis unload this DLL, which is only safe once no hook can call into it.
        return removed ? Jarvis::ePIR_GenericFailure : Jarvis::ePIR_Success;
    }

    for (Feature* feature : s_features)
        feature->WritePatches();

    DifficultyTiers::Apply(s_tiers);

    if (!s_core.IsOn())
    {
        s_loot.Remove();
        s_buffs.Remove();
        s_cursor.Remove();
    }

    MasterUI::SwitchOff(!s_loot.IsOn(), !s_cursor.IsOn());

    if (s_crash.IsOn())
        CrashReport::Start();

    if (s_guard.IsOn())
        DllGuard::Start();

    return Jarvis::ePIR_Success;
}

extern "C" __declspec(dllexport) void JarvisPlugin_Shutdown()
{
    if (s_crash.IsOn())
        Tbue::CrashReport::Stop();

    // The difficulty table lives in the game's own memory and may still be read while the game closes, so it stays.
    for (Tbue::Feature* feature : s_features)
    {
        if (feature != &s_tiers)
            feature->Disable();
    }

    Tbue::Api()->ApplyQueued();
    Tbue::ShaderCache::Stop();
    Tbue::Log("shut down");
}
