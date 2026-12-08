#pragma once
#include "CoreMinimal.h"

namespace SurvivalReloadPose
{
// Boundaries of ReloadStart, Reload and ReloadEnd in the 2.1083 s service take.
constexpr double LoopStart = .658333;
constexpr double LoopEnd = 1.4;
constexpr double Seated = 1.30;
constexpr double Loop = LoopEnd - LoopStart;

inline double ShotgunClipTime(double Time, int32 Shells)
{
    const double Extra = FMath::Max(0, Shells-1)*Loop;
    if (Time < LoopStart) return Time;
    if (Time >= LoopEnd+Extra) return Time-Extra;
    return LoopStart + FMath::Fmod(Time-LoopStart, Loop);
}

inline int32 ShotgunSeated(double Time, int32 Shells)
{
    return FMath::Clamp(1+FMath::FloorToInt((Time-Seated)/Loop), 0, Shells);
}
}
