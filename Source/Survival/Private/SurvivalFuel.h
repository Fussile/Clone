#pragma once

#include <algorithm>

namespace SurvivalFuel
{
// Both quantities use the same units. Consume a homogeneous blend so topping
// up a tank changes its performance gradually, including the last partial can.
struct Burn { float Work, Wear; };

inline Burn Consume(float& tank, float& raw, float demand)
{
    if (tank <= 0.f || demand <= 0.f) return {};
    const float fraction = std::clamp(raw / tank, 0.f, 1.f);
    const float cost = 1.f + .5f * fraction;
    const float used = std::min(tank, demand * cost);
    tank -= used;
    raw = std::clamp(raw - used*fraction, 0.f, tank);
    return {used/cost, used/cost * (1.f + 2.f*fraction)};
}
}
