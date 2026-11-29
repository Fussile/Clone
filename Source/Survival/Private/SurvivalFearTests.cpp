#include "SurvivalFear.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivorFearScenarios, "Survival.Character.FearScenarios",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivorFearScenarios::RunTest(const FString& Parameters)
{
    using namespace SurvivalFear;
    const auto AfterThirtySeconds = [](FThreat Threat, int Shots, int Targets, float Exhaustion = 0.f, float StressLoad = 0.f)
    {
        FState State;
        for (int Step = 0; Step < 60; ++Step)
            State.Advance(.5f, Threat, StressLoad, Exhaustion, Shots, Targets, false, false);
        return State.Value;
    };
    const FThreat Crowd{8, 0, false};
    const FThreat Doorway{8, 3, false};
    const FThreat Surrounded{8, 3, true};
    const float Watching = AfterThirtySeconds(Crowd, 0, 0);
    const float Defending = AfterThirtySeconds(Crowd, 7, 4);
    const float Encircled = AfterThirtySeconds(Surrounded, 7, 4);
    TestEqual(TEXT("Exhaustion and illness alone do not frighten a safe player"), AfterThirtySeconds({}, 0, 0, 1.f, 1.f), 0.f);
    TestEqual(TEXT("Target practice in safety"), AfterThirtySeconds({}, 7, 0), 0.f);
    TestEqual(TEXT("Isolated quiet bow kill"), AfterThirtySeconds({1, 0, false}, 0, 1), 0.f);
    TestTrue(TEXT("Undetected group creates bounded fear"), Watching > 0.f && Watching < 27.f);
    TestTrue(TEXT("Sustained rooftop fire matters without landing a hit"), AfterThirtySeconds(Crowd, 7, 0) > Watching);
    TestTrue(TEXT("Rapidly engaging different enemies matters"), Defending > AfterThirtySeconds(Crowd, 7, 1));
    TestTrue(TEXT("Encirclement adds to equally close enemies at a doorway"),
        AfterThirtySeconds(Surrounded, 0, 0) > AfterThirtySeconds(Doorway, 0, 0));
    TestTrue(TEXT("A roof is safer than close encirclement"), Defending < Encircled);
    TestTrue(TEXT("Exhaustion in combat increases fear"), AfterThirtySeconds(Doorway, 0, 0, 1.f) > AfterThirtySeconds(Doorway, 0, 0));
    const float Load = Stress(40, 10, 10, true, 20);
    TestTrue(TEXT("Injury, deprivation, sickness and low oxygen amplify growth"),
        AfterThirtySeconds(Doorway, 0, 0, 0.f, Load) > AfterThirtySeconds(Doorway, 0, 0));
    FState Survivor;
    Survivor.Injure(20, 0);
    TestTrue(TEXT("Getting hurt directly adds fear"), Survivor.Value > 0.f);
    Survivor.Injure(500, Load);
    TestEqual(TEXT("Fear is bounded"), Survivor.Value, 100.f);
    Survivor.Advance(200.f, {}, Load, 1.f, 0, 0, false, false);
    TestEqual(TEXT("Fear recovers in safety while injured"), Survivor.Value, 0.f);
    TestEqual(TEXT("Mild tension leaves handling steady"), Handling(10.f), 0.f);
    TestEqual(TEXT("Maximum handling penalty is bounded"), Handling(100.f), 1.f);
    return true;
}
#endif
