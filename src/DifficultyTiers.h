#pragma once

#include "Feature.h"

// Five difficulty tiers (Normal, Heroic, Superheroic, Cosmic, Omega) in the client's difficulty selector instead of three.
namespace Tbue::DifficultyTiers
{

void Setup(Feature& feature);
void SetupRegions(Feature& regions, Feature& feature);  // the hooks, kept apart so that they can be taken off at shutdown
void Apply(const Feature& feature);                     // after the patches are written

}  // namespace Tbue::DifficultyTiers
