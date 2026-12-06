#pragma once

#include <algorithm>
#include <cmath>

// Vital inputs and fear are on the same 0–100 scale as the character status panel.
namespace SurvivalFear
{
inline float Deficit(float Value, float Threshold)
{
    return std::clamp(1.f - Value / Threshold, 0.f, 1.f);
}

inline float Stress(float Health, float Food, float Water, bool Sick, float Oxygen, float FoodThreshold = 35.f)
{
    return .65f * Deficit(Health, 100.f) + .35f * Deficit(Food, FoodThreshold) +
        .45f * Deficit(Water, 40.f) + (Sick ? .4f : 0.f) + .4f * Deficit(Oxygen, 35.f);
}

struct FThreat
{
    int Visible = 0;
    int Closing = 0;
    bool Surrounded = false;
};

struct FState
{
    float Value = 0.f;

    void Injure(int LostHealth, float StressLoad)
    {
        Value = std::min(100.f, Value + .42f * LostHealth * (1.f + StressLoad));
    }

    void Advance(float Seconds, const FThreat& Threat, float StressLoad, float Exhaustion,
        int RecentShots, int DistinctTargets, bool RecentEnemyStrike, bool RecentCrowd)
    {
        const float Crowd = std::clamp((Threat.Visible - 1) / 7.f, 0.f, 1.f);
        const float Close = std::clamp(Threat.Closing / 3.f, 0.f, 1.f);
        const bool Fighting = Threat.Closing > 0 || RecentEnemyStrike || DistinctTargets > 1 ||
            (RecentShots > 0 && (Threat.Visible > 0 || RecentCrowd || DistinctTargets > 0));
        const float Volley = Fighting ? std::clamp((RecentShots - 1) / 6.f, 0.f, 1.f) : 0.f;
        const float Switching = std::clamp((DistinctTargets - 1) / 3.f, 0.f, 1.f);
        const float Fatigue = Fighting ? Exhaustion : 0.f;
        const float Danger = 30.f * Close + (Threat.Surrounded ? 32.f : 0.f) + (RecentEnemyStrike ? 14.f : 0.f);
        const float Target = std::min(100.f, 27.f * Crowd + Danger + 25.f * Volley + 28.f * Switching + 22.f * Fatigue);
        // Acclimate to a continuing sighting. Stress increases the speed of fear gain.
        const float Rate = Target > Value ? (.030f + .035f * Close) * (1.f + StressLoad) : .045f;
        Value += (Target - Value) * (1.f - std::exp(-Rate * Seconds));
        if (Target == 0.f && Value < .1f) Value = 0.f;
    }
};

inline float Handling(float Value)
{
    return std::clamp((Value - 12.f) / 88.f, 0.f, 1.f);
}
}
