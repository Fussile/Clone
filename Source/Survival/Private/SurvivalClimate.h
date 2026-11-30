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

struct FRegion
{
    double Desert = 0.;
    double Arctic = 0.;
};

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

inline double DaylightHours(ESeason Season, FRegion Region)
{
    constexpr double Hours[] = {12., 6., 12., 18.};
    return Hours[static_cast<int>(Season)] + Region.Desert - Region.Arctic;
}

inline double SolarAngle(double Minute, FRegion Region)
{
    const double Length = DaylightHours(Season(Minute), Region);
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

inline FWeather Weather(double Minute, FRegion Region, int Seed, double MistSuitability)
{
    const auto Current = Season(Minute);
    const double Temperate = 1. - std::max(Region.Desert, Region.Arctic);
    const double RainChance = Current == ESeason::Fall || Current == ESeason::Spring ? .55 : .30;
    const double SnowChance = Current == ESeason::Winter ? .65 : .43;
    const double DustChance = Current == ESeason::Summer ? .44 : .28;
    const double Hour = std::fmod(Minute / 60., 24.);
    const double Dawn = 12. - DaylightHours(Current, Region) * .5;
    const double Morning = 1. - Smooth(1., 4., std::abs(Hour - Dawn));
    return {
        Temperate * EventStrength(Minute, Seed, 0, RainChance),
        Region.Arctic * EventStrength(Minute, Seed, 1, SnowChance),
        Region.Desert * EventStrength(Minute, Seed, 2, DustChance),
        (1. - Region.Desert) * MistSuitability * std::max(.35 * Morning,
            EventStrength(Minute, Seed, 3, .25))
    };
}
}
