#pragma once

#include "Feature.h"

namespace Tbue::Hitching
{

// No forced garbage collection each time a piece of the map unloads.
void Setup(Feature& feature);

}  // namespace Tbue::Hitching
