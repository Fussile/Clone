#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// One instance per survivor. Times are real game-world seconds, independent of the calendar.
struct FSurvivalHordePressure
{
    double Pressure = 0.;
    double RecentWealth = 0.;
    double PeakWealth = 0.;
    double WarningAt = -1.;
    double RestUntil = 0.;
    double LastSampleAt = -1.;
    std::int64_t LastExperience = 0;
    int WarnedStage = 1;

    int Stage(int Level, double CarriedValue) const
    {
        const int Base = 1 + std::max(0, Level - 1) / 5;
        const double Wealth = std::max(RecentWealth, CarriedValue);
        const int Bonus = std::min(1 + Base / 3, static_cast<int>(std::log2(1. + Wealth / 600.)));
        return std::clamp(std::max(WarnedStage, Base + Bonus), 1, 24);
    }

    void Observe(double Now, int LevelCost, std::int64_t Experience, double Wealth, bool Engaged)
    {
        const bool First = LastSampleAt < 0.;
        const double Elapsed = First ? 0. : std::max(0., Now - LastSampleAt);
        // Remember valuable equipment for a while after it goes into storage.
        RecentWealth = std::max(Wealth, RecentWealth * std::exp2(-Elapsed / 1800.));
        if (Engaged) RestUntil = Now + 300.;
        if (!First && !Engaged && Now >= RestUntil)
        {
            const double NewXP = static_cast<double>(std::max<std::int64_t>(0, Experience - LastExperience));
            const double NewWealth = std::max(0., std::log2((600. + Wealth) / (600. + PeakWealth)));
            Pressure = std::min(100., Pressure + 42. * NewXP / std::max(100, LevelCost)
                + 12. * NewWealth + (WarningAt >= 0. ? Elapsed * .09 : 0.));
        }
        PeakWealth = std::max(PeakWealth, Wealth);
        LastExperience = Experience;
        LastSampleAt = Now;
    }

    bool NeedsScouts() const { return WarningAt < 0. && Pressure >= 55.; }
    void Warn(double Now, int StageAtWarning) { WarningAt = Now; WarnedStage = StageAtWarning; }
    bool Ready(double Now, bool Night) const
    {
        return Night && WarningAt >= 0. && Now >= WarningAt + 180. && Pressure >= 100.;
    }
    void StartRecovery(double Now)
    {
        WarningAt = -1.;
        WarnedStage = 1;
        Pressure = 0.;
        RestUntil = Now + 300.;
    }
};
