#pragma once

#include "Feature.h"

// Runs the game's Direct3D 9 on DXVK (Vulkan) instead of the Windows Direct3D 9, which takes away most of the short freezes
// the old driver path causes. Needs d3d9_dxvk.dll next to the game exe: the 64-bit d3d9.dll of DXVK 3.1.1, renamed.
// Without that file, or when DXVK cannot start (no Vulkan driver), the game uses Windows Direct3D as before.
namespace Tbue::Dxvk
{

// SHA-256 of the only file that is loaded as DXVK.
inline constexpr char kSha256[] = "c126316f7478eaff1ad8087702eda5930f2400187b9c8b3592219c34f6632780";

void Setup(Feature& feature);

}  // namespace Tbue::Dxvk
