#pragma once

#include "Feature.h"

namespace Tbue::CrashReport
{

// Writes TbueCrash\crash_<time>.txt and .dmp in Plugins\Tahiti when the client crashes.
void Setup(Feature& feature);
void Start();
void Stop();

}  // namespace Tbue::CrashReport
