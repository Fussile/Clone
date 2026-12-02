#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace SurvivalClimate
{
constexpr double DaySeconds = 75. * 60.;
constexpr int MinutesPerDay = 1440;
constexpr double StartMinute = 8. * 60.;
constexpr int DaysPerSeason = 14;
constexpr double Pi = 3.141592653589793;

enum class ESeason { Fall, Winter, Spring, Summer };
enum class EWeather { Clear, Rain, Snow, Dust, Fog };

inline double Smooth(double Low, double High, double Value)
{
    const double Alpha = std::clamp((Value - Low) / (High - Low), 0., 1.);
    return Alpha * Alpha * (3. - 2. * Alpha);
}

inline double CalendarMinute(double MinuteAtSync, double ElapsedSeconds, double SecondsPerDay)
{
    return MinuteAtSync + std::max(0., ElapsedSeconds) * MinutesPerDay / std::max(60., SecondsPerDay);
}

inline ESeason Season(double Minute)
{
    return static_cast<ESeason>(static_cast<int>(std::max(0., Minute - StartMinute) / (MinutesPerDay * DaysPerSeason)) % 4);
}

// Keep the clock and the offset within the season when previewing another season.
inline int DayInSeason(int Minute, ESeason Target)
{
    constexpr int Span = MinutesPerDay * DaysPerSeason;
    const int Offset = std::max(0, Minute - static_cast<int>(StartMinute));
    const int TargetMinute = (Offset / (4 * Span)) * (4 * Span) + static_cast<int>(Target) * Span
        + Offset % Span + static_cast<int>(StartMinute);
    return 1 + TargetMinute / MinutesPerDay + (Minute < StartMinute ? 1 : 0);
}

inline float FreshSnowCm(ESeason Current, double Strength, float ElapsedSeconds)
{
    return Current == ESeason::Winter ? float(std::clamp(Strength, 0., 1.) * .30 * ElapsedSeconds) : 0.f;
}

inline float SnowpackDepth(float Previous, float Fall, ESeason Current, float ElapsedSeconds)
{
    const float Melt = Current == ESeason::Winter ? 0.f : .15f * ElapsedSeconds;
    return std::clamp(Previous + Fall - Melt, 0.f, 14.f);
}

inline float RefilledSnow(float Depth, float TotalFall, float ClearMark)
{
    return std::clamp(TotalFall - ClearMark, 0.f, Depth);
}

inline double DaylightHours(ESeason Season)
{
    constexpr double Hours[] = {12., 6., 12., 18.};
    return Hours[static_cast<int>(Season)];
}

inline double SolarAngle(double Minute)
{
    const double Length = DaylightHours(Season(Minute));
    const double Hour = std::fmod(Minute / 60., 24.);
    const double SinceDawn = std::fmod(Hour + Length * .5 + 12., 24.);
    return SinceDawn < Length ? SinceDawn * 180. / Length
        : 180. + (SinceDawn - Length) * 180. / (24. - Length);
}

inline double MoonPhase(double Minute)
{
    return std::fmod(std::max(0., Minute - StartMinute), 14. * MinutesPerDay) / (14. * MinutesPerDay);
}

inline double MoonIllumination(double Minute)
{
    return .5 + .5 * std::cos(2. * Pi * MoonPhase(Minute));
}

struct FWeather
{
    double Rain = 0.;
    double Snow = 0.;
    double Dust = 0.;
    double Fog = 0.;

    double CloudCover() const { return std::clamp(.8 * Rain + .75 * Snow + .9 * Dust + .4 * Fog, 0., 1.); }
};

inline double EventStrength(double Minute, int Seed, std::uint32_t Stream, double Chance)
{
    // Independent weather in six-hour windows. Ramp through clear skies at each boundary.
    constexpr double Window = 360.;
    std::uint32_t Roll = static_cast<std::uint32_t>(Minute / Window) + 0x9e3779b9u *
        (Stream + 1u + static_cast<std::uint32_t>(Seed));
    Roll = (Roll ^ (Roll >> 16)) * 0x7feb352du;
    Roll = (Roll ^ (Roll >> 15)) * 0x846ca68bu;
    Roll ^= Roll >> 16;
    if ((Roll & 65535u) / 65536. >= Chance) return 0.;
    const double Fraction = std::fmod(Minute, Window) / Window;
    return Smooth(.03, .20, Fraction) * (1. - Smooth(.78, .99, Fraction)) *
        (.55 + .45 * (Roll >> 16) / 65535.);
}

inline FWeather Weather(double Minute, int Seed, double MistSuitability)
{
    const auto Current = Season(Minute);
    const bool Winter = Current == ESeason::Winter;
    const double RainChance = Winter ? .15 : Current == ESeason::Summer ? .28 : .55;
    const double Snow = Winter ? EventStrength(Minute, Seed, 1, .65) : 0.;
    const double Hour = std::fmod(Minute / 60., 24.);
    const double Dawn = 12. - DaylightHours(Current) * .5;
    const double Dusk = 24. - Dawn;
    const double Evening = 1. - Smooth(.5, 3., std::abs(Hour - Dusk));
    const double Morning = 1. - Smooth(1., 4., std::abs(Hour - Dawn));
    const double Rain = Snow > 0. ? 0. : EventStrength(Minute, Seed, 0, RainChance);
    const double Moisture = .40 + .35 * EventStrength(std::max(0.,Minute-120.),Seed,0,.8) + .25 * std::max(Rain,Snow);
    const double Condensation = Moisture*(Winter ? 1.45 : Current==ESeason::Fall ? 1.2 : .82)
        * std::max(Morning, .90*Evening);
    return {
        Rain,
        Snow,
        0.,
        MistSuitability * std::max(Condensation,
            EventStrength(Minute, Seed, 3, .25))
    };
}
}
