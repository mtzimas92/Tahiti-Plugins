#pragma once

#include "Feature.h"

namespace Tbue::StreamingGc
{

// The game no longer runs a full garbage collection every time a map cell finishes unloading.
void Setup(Feature& feature);

}  // namespace Tbue::StreamingGc
