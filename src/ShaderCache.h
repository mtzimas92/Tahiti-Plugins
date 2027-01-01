#pragma once

#include "Feature.h"

namespace Tbue::ShaderCache
{

// Each shader is made once and kept, and the ones from earlier sessions are made while the game starts.
void Setup(Feature& feature);
void Stop();

}  // namespace Tbue::ShaderCache
