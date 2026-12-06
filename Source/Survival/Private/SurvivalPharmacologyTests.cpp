#include "SurvivalInjuries.h"
#include "SurvivalPharmacology.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalPharmacyTest, "Survival.Health.PharmacologyAndWoundSites",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalPharmacyTest::RunTest(const FString&)
{
    using namespace SurvivalPharma;
    State effects;
    TestTrue(TEXT("New effect starts once"),effects.start(Effect::Amphetamines) && !effects.start(Effect::Amphetamines));
    const float recovery=effects.staminaRate(true);
    effects.start(Effect::EnergyDrink);
    TestTrue(TEXT("Stimulant recovery is capped"),effects.staminaRate(true)==recovery);
    effects.start(Effect::Vicodin);
    TestTrue(TEXT("Pain relief is partial"),effects.mobility(.4f)>.4f && effects.mobility(.4f)<1.f);
    effects.advance(151);
    TestTrue(TEXT("Effects expire"),effects.mobility(.4f)==.4f && effects.staminaRate(true)==0);
    using namespace SurvivalInjury;
    SurvivalInjury::State wounds;
    auto hit=[](){return 0.f;};
    wounds.strike(Source::Sharp,Zone::Arm,Protection::None,10,1,hit,true);
    wounds.advance(5,false,false,hit);
    wounds.strike(Source::Sharp,Zone::Leg,Protection::None,10,1,hit,false);
    const int cut=int(Condition::Cut);
    TestTrue(TEXT("Separate limbs retain their own clocks"),wounds.wounds[int(Site::RightArm)][cut]==205 &&
        wounds.wounds[int(Site::LeftLeg)][cut]==210 && wounds.wounds[int(Site::RightLeg)][cut]==0);
    wounds.treat(Care::Dressing);
    TestTrue(TEXT("Dressing clears both sites"),wounds.wounds[int(Site::RightArm)][cut]==0 && wounds.wounds[int(Site::LeftLeg)][cut]==0);
    return true;
}
#endif
