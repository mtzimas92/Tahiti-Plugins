#pragma once

#include "Feature.h"

// Refuses DLLs that another program pushes into the running game, and tells the server at each login what is loaded:
// "tbue|plugin version|DLLs that are not allowed|other DLLs from the game folder with their fingerprints".
//
// Always allowed: this plugin, the Jarvis that loaded it, original game files, files in the Windows folder that Windows or an
// administrator put there, and files with a valid signature (Steam, Discord, NVIDIA, OBS...).
// Allowed until the first login, and reported: other files in the game folder (ReShade, dgVoodoo and their add-ons).
// Anything else, or anything unknown in the Plugins folder, is not allowed.
namespace Tbue::DllGuard
{

void Setup(Feature& feature, const char* pluginVersion);
void Start();  // after the hooks are enabled: logs what was already loaded

}  // namespace Tbue::DllGuard
