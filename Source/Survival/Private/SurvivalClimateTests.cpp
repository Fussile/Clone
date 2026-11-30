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
    TestEqual(TEXT("Summer temperate daylight"), DaylightHours(ESeason::Summer), 18.);
    TestEqual(TEXT("Winter temperate daylight"), DaylightHours(ESeason::Winter), 6.);
    TestTrue(TEXT("Full to new and back"), MoonIllumination(AtDay(0)) > .999 &&
        MoonIllumination(AtDay(7)) < .001 && MoonIllumination(AtDay(14)) > .999);
    const double WinterNoon = AtDay(15) + 4. * 60.;
    TestEqual(TEXT("Winter noon"), SolarAngle(WinterNoon), 90.);
    TestEqual(TEXT("Winter dusk"), SolarAngle(WinterNoon + 3. * 60.), 180.);
    const double SummerNoon = AtDay(43) + 4. * 60.;
    TestEqual(TEXT("Summer dusk"), SolarAngle(SummerNoon + 9. * 60.), 180.);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalClimateRegions, "Survival.World.RegionalWeather",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalClimateRegions::RunTest(const FString& Parameters)
{
    using namespace SurvivalClimate;
    double SnowPeak = 0., RainPeak = 0., MistPeak = 0.;
    bool bSeasonal = true, bRepeatable = true, bAltitudeReducesFog = true;
    for (int Minute = 0; Minute < 56 * MinutesPerDay; Minute += 30)
    {
        const auto Valley = Weather(Minute,193,1.);
        const auto Ridge = Weather(Minute,193,.2);
        RainPeak = std::max(RainPeak, Valley.Rain);
        SnowPeak = std::max(SnowPeak, Valley.Snow);
        MistPeak = std::max(MistPeak, Valley.Fog);
        bSeasonal &= Valley.Dust == 0. && (Valley.Snow == 0. ||
            (Season(Minute) == ESeason::Winter && Valley.Rain == 0.));
        bRepeatable &= Valley.Rain == Ridge.Rain && Valley.Snow == Ridge.Snow;
        bAltitudeReducesFog &= Ridge.Fog <= Valley.Fog;
    }
    TestTrue(TEXT("Rain, snow and mist occur across the year"), SnowPeak>.5 && RainPeak>.5 && MistPeak>.5);
    TestTrue(TEXT("Winter snow and temperate storms"), bSeasonal);
    TestTrue(TEXT("All elevations share precipitation"), bRepeatable);
    TestTrue(TEXT("Low ground is more suitable for fog"), bAltitudeReducesFog);
    return true;
}
#endif
