#pragma once

#include "Feature.h"

namespace Tbue::PowerDesync
{

// A power press the server refuses no longer leaves a resource stuck or a cooldown running on the client.
void Setup(Feature& feature);

}  // namespace Tbue::PowerDesync
