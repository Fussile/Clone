#pragma once
#include "CoreTypes.h"

enum class ESurvivalSound : uint8
{
#define SURVIVAL_SOUND(Name, Stem) Name,
#include "SurvivalSoundEvents.inl"
#undef SURVIVAL_SOUND
    Count
};
