#include "SurvivalClimate.h"
#include "SurvivalHordePressure.h"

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalWeatherPreview, "Survival.World.SeasonPreviewAndMist",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalWeatherPreview::RunTest(const FString& Parameters)
{
    using namespace SurvivalClimate;
    bool bPreservesSeason = true;
    for (int Minute = 0; Minute < 112 * MinutesPerDay; Minute += 31)
        for (int Index = 0; Index < 4; ++Index)
        {
            const auto Target = static_cast<ESeason>(Index);
            const int Day = DayInSeason(Minute, Target);
            bPreservesSeason &= Season((Day - 1) * MinutesPerDay + Minute % MinutesPerDay) == Target;
        }
    TestTrue(TEXT("Preview reaches the requested season at the original wall-clock time"), bPreservesSeason);
    const float Fall = FreshSnowCm(ESeason::Winter, 1., 10.f);
    TestEqual(TEXT("Winter snow accumulates over time"), SnowpackDepth(0.f,Fall,ESeason::Winter,10.f), 3.f);
    TestEqual(TEXT("Clear winter retains the existing pack"), SnowpackDepth(3.f,0.f,ESeason::Winter,10.f), 3.f);
    TestEqual(TEXT("Only subsequent snowfall fills a shoveled patch"), RefilledSnow(14.f,28.f,25.f), 3.f);
    TestEqual(TEXT("Spring thaws the pack"), SnowpackDepth(3.f,0.f,ESeason::Spring,30.f), 0.f);
    // Compare seasonal sunrise and sunset across weather seeds so a single front cannot dominate.
    const auto Mist = [](int Day, int Hour)
    {
        double Sum = 0.;
        for (int Seed = 0; Seed < 128; ++Seed) Sum += Weather(Day * MinutesPerDay + Hour * 60, Seed, 1.).Fog;
        return Sum;
    };
    TestTrue(TEXT("Valley mist peaks near sunrise and sunset"), Mist(2, 6) > Mist(2, 12) && Mist(2, 18) > Mist(2, 12));
    TestTrue(TEXT("Winter dawn has more mist than summer dawn"), Mist(16, 9) > Mist(44, 3));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalHordeEscalation, "Survival.Encounters.ProgressionAndWarnings",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalHordeEscalation::RunTest(const FString& Parameters)
{
    FSurvivalHordePressure Director;
    Director.Observe(0., 100, 0, 0., false);
    Director.Observe(4500., 100, 0, 0., false);
    TestEqual(TEXT("An idle day adds no pressure"), Director.Pressure, 0.);
    Director.Observe(4502., 100, 100, 8000., false);
    const double PeakPressure = Director.Pressure;
    Director.Observe(4504., 100, 100, 0., false);
    Director.Observe(4506., 100, 100, 8000., false);
    TestEqual(TEXT("Stashing and retrieving the same haul earns no pressure"), Director.Pressure, PeakPressure);
    TestTrue(TEXT("Progress attracts scouts"), Director.NeedsScouts());
    TestTrue(TEXT("A rich beginner gets at most one bonus tier"), Director.Stage(1, 1000000.) <= 2);
    const int Tier = Director.Stage(41, 8000.);
    Director.Warn(4506., Tier);
    Director.Observe(4508., 100, 500, 0., false);
    TestTrue(TEXT("Dropping a loadout preserves the announced tier"), Director.Stage(41, 0.) == Tier);
    TestTrue(TEXT("Warnings allow preparation and daylight delays the attack"),
        !Director.Ready(4508., true) && !Director.Ready(4700., false) && Director.Ready(4700., true));
    Director.StartRecovery(4700.);
    Director.Observe(4800., 100, 600, 8000., true);
    Director.Observe(4900., 100, 700, 8000., false);
    TestEqual(TEXT("A finished wave grants recovery time"), Director.Pressure, 0.);
    TestTrue(TEXT("High level creates a floor with an empty pack"), Director.Stage(41, 0.) > Director.Stage(1, 100000.));
    return true;
}
#endif
