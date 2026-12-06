#pragma once

#include <algorithm>
#include <array>

namespace SurvivalPharma
{
// All durations and modifiers are fictional gameplay tuning.
enum class Effect { Epinephrine, Amphetamines, Vicodin, EnergyDrink, Cigarettes, Beer, Count };
constexpr std::array<float,6> Duration{35,150,150,75,65,100};
struct State
{
    std::array<float,Duration.size()> remaining{};
    bool active(Effect e) const { return remaining[static_cast<int>(e)]>0; }
    bool start(Effect e)
    {
        if (active(e)) return false;
        remaining[static_cast<int>(e)]=Duration[static_cast<int>(e)];
        return true;
    }
    void advance(float dt)
    {
        for (auto& time:remaining) time=std::max(0.f,time-dt);
    }
    float hungerThreshold() const { return active(Effect::Cigarettes) ? 20.f : 35.f; }
    bool hungry(float food) const { return food < hungerThreshold(); }
    float weaponProficiency() const { return active(Effect::Amphetamines) ? 1.15f : 1.f; }
    float healthRecovery(float dt) const
    {
        return .16f * std::min(dt, remaining[static_cast<int>(Effect::Vicodin)]);
    }
    float staminaRate(bool sprint) const
    {
        float bonus=active(Effect::Amphetamines) ? 3.f : active(Effect::EnergyDrink) ? 1.8f : 0.f;
        if (active(Effect::Epinephrine)) bonus=std::max(bonus,4.f);
        if (sprint && active(Effect::Cigarettes)) bonus-=2.f;
        return bonus;
    }
    float mobility(float injured) const
    {
        if (active(Effect::Vicodin)) injured+=(1.f-injured)*.3f;
        return injured*(active(Effect::Beer) ? .87f : 1.f);
    }
    float handlingPenalty() const
    {
        return (active(Effect::Beer) ? .25f : 0.f)+(active(Effect::Epinephrine) ? .08f : 0.f);
    }
};
}
