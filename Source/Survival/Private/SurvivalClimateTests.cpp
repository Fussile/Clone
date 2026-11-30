#include "SurvivalClimate.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalClimateCalendar, "Survival.World.ClimateCalendar",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalClimateCalendar::RunTest(const FString& Parameters)
{
    using namespace SurvivalClimate;
    const auto AtDay = [](double Day) { return CalendarMinute(StartMinute, Day * DaySeconds, DaySeconds); };
    TestEqual(TEXT("24 hours take 75 minutes"), CalendarMinute(StartMinute, 4500., DaySeconds) - StartMinute, 1440.);
    TestTrue(TEXT("Season advances every fourteen elapsed days"),
        Season(AtDay(0)) == ESeason::Fall && Season(AtDay(14) - 1.) == ESeason::Fall &&
        Season(AtDay(14)) == ESeason::Winter && Season(AtDay(28)) == ESeason::Spring &&
        Season(AtDay(42)) == ESeason::Summer && Season(AtDay(56)) == ESeason::Fall);
    TestEqual(TEXT("Summer temperate daylight"), DaylightHours(ESeason::Summer, {}), 18.);
    TestEqual(TEXT("Winter temperate daylight"), DaylightHours(ESeason::Winter, {}), 6.);
    TestEqual(TEXT("Longer desert day"), DaylightHours(ESeason::Summer, {1., 0.}), 19.);
    TestEqual(TEXT("Longer arctic night"), DaylightHours(ESeason::Winter, {0., 1.}), 5.);
    TestTrue(TEXT("Full to new and back"), MoonIllumination(AtDay(0)) > .999 &&
        MoonIllumination(AtDay(7)) < .001 && MoonIllumination(AtDay(14)) > .999);
    const double WinterNoon = AtDay(15) + 4. * 60.;
    TestEqual(TEXT("Winter noon"), SolarAngle(WinterNoon, {}), 90.);
    TestEqual(TEXT("Winter dusk"), SolarAngle(WinterNoon + 3. * 60., {}), 180.);
    const double SummerNoon = AtDay(43) + 4. * 60.;
    TestEqual(TEXT("Summer dusk"), SolarAngle(SummerNoon + 9. * 60., {}), 180.);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalClimateRegions, "Survival.World.RegionalWeather",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalClimateRegions::RunTest(const FString& Parameters)
{
    using namespace SurvivalClimate;
    double DustPeak = 0., SnowPeak = 0., RainPeak = 0., MistPeak = 0.;
    bool bRegionalBounds = true, bRepeatable = true, bAltitudeReducesFog = true;
    for (int Minute = 0; Minute < 56 * MinutesPerDay; Minute += 30)
    {
        const auto Desert = Weather(Minute, {1., 0.}, 193, 1.);
        const auto Arctic = Weather(Minute, {0., 1.}, 193, 1.);
        const auto Temperate = Weather(Minute, {}, 193, 1.);
        const auto Same = Weather(Minute, {}, 193, 1.);
        RainPeak = std::max(RainPeak, Temperate.Rain);
        MistPeak = std::max(MistPeak, Temperate.Fog);
        SnowPeak = std::max(SnowPeak, Arctic.Snow);
        DustPeak = std::max(DustPeak, Desert.Dust);
        bRegionalBounds &= Desert.Rain == 0. && Desert.Snow == 0. && Desert.Fog == 0. &&
            Arctic.Rain == 0. && Arctic.Dust == 0. && Temperate.Dust == 0. && Temperate.Snow == 0.;
        bRepeatable &= Same.Rain == Temperate.Rain && Same.Fog == Temperate.Fog;
        bAltitudeReducesFog &= Weather(Minute, {}, 193, .2).Fog <= Temperate.Fog;
    }
    TestTrue(TEXT("Each biome gets its expected weather"), DustPeak > .5 && SnowPeak > .5 && RainPeak > .5 && MistPeak > .5);
    TestTrue(TEXT("Full biome weather stays in its biome"), bRegionalBounds);
    TestTrue(TEXT("A shared seed and clock give clients identical storms"), bRepeatable);
    TestTrue(TEXT("Low ground is more suitable for fog than high ground"), bAltitudeReducesFog);
    return true;
}
#endif
