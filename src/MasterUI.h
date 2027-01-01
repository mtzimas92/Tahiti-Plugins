#pragma once

#include "Feature.h"

// DPS meter (/dps), movable panels (/ui), mouse cursor (/cursor), loot filter (/lootfilter) and buff list,
// from the MHO Master Patch (Mekanation/mhomasterpatcher). Everything else needs the core.
namespace Tbue::MasterUI
{

void SetupCore(Feature& feature);
void SetupLootFilter(Feature& feature);
void SetupBuffList(Feature& feature);
void SetupCursor(Feature& feature);
void SetupCloset(Feature& feature);
void SetupCraft(Feature& feature);
void SetupRun(Feature& feature);
void SetupSort(Feature& feature);
void SetupBulk(Feature& feature);
void SetupCompare(Feature& feature);

// Tells the drawing and chat code which parts are not available.
void SwitchOff(bool lootFilter, bool cursor);

}  // namespace Tbue::MasterUI
