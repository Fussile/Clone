#include "SurvivalInjuries.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalInjuryRules, "Survival.Health.InjuryRules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalInjuryRules::RunTest(const FString&)
{
    using namespace SurvivalInjury;
    using C=Condition;
    const auto hit=[](){return 0.f;};
    const auto miss=[](){return .999f;};
    TestTrue(TEXT("Safe landing"),FallDamage(300)==0);
    TestTrue(TEXT("First damage point carries zero injury risk"),FallDamage(301)==1 && FallRisk(1)==0.);
    TestTrue(TEXT("Lethal drop"),FallDamage(1200)==MaxHealth);
    for (int hp=2; hp<=MaxHealth; ++hp)
        TestTrue(TEXT("Risk grows with max-health fraction"),FallRisk(hp)>FallRisk(hp-1));

    State leg;
    leg.land(50,0,.9);
    TestTrue(TEXT("Nonlethal fall can sprain ankle"),leg.has(C::Sprain));
    leg.treat(Care::Cast);
    const float sprain=leg.time(C::Sprain);
    for (int i=0;i<45;++i) leg.advance(1,true,true,hit);
    TestTrue(TEXT("Cast prevents sprint escalation and pauses sprain recovery"),leg.time(C::Sprain)==sprain && !leg.has(C::Fracture));
    leg.land(90,0,0);
    TestTrue(TEXT("A fresh fall can break the supported leg"),leg.has(C::Fracture) && !leg.has(C::Sprain));
    const float speed=leg.speed();
    leg.treat(Care::Cast);
    const float fracture=leg.time(C::Fracture);
    int damage=0;
    for (int i=0;i<45;++i) damage+=leg.advance(1,true,false,hit);
    TestTrue(TEXT("Cast permits walking and faster recovery"),damage==0 && leg.time(C::Fracture)<fracture-45 && leg.speed()>speed);

    State casualty;
    casualty.strike(Source::Rifle,Zone::Chest,Protection::None,10,1,hit);
    for (int i=0;i<11;++i) casualty.advance(1,false,false,miss);
    TestTrue(TEXT("Lung injury precedes hypoxia"),casualty.has(C::Lung) && !casualty.has(C::Hypoxia));
    for (int i=0;i<45;++i) casualty.advance(1,false,false,miss);
    TestTrue(TEXT("Delayed respiratory and blood-loss complications"),casualty.has(C::Hypoxia) && casualty.has(C::Hypotension));
    TestTrue(TEXT("Dressing controls external wounds"),casualty.treat(Care::Dressing) && !casualty.has(C::Bleeding) && casualty.has(C::InternalBleed));
    TestTrue(TEXT("Trauma kit resolves severe conditions"),casualty.treat(Care::TraumaKit) && !casualty.has(C::InternalBleed) && !casualty.has(C::Lung) && casualty.blood==100);
    State protectedHit;
    const int hp=protectedHit.strike(Source::Handgun,Zone::Chest,Protection::Soft,10,1,hit);
    TestTrue(TEXT("Armor absorbs matching projectile and leaves impact injury"),hp<10 && protectedHit.has(C::Contusion) && !protectedHit.has(C::Lung));
    State zombie;
    zombie.strike(Source::Zombie,Zone::Arm,Protection::None,10,2,hit);
    TestTrue(TEXT("Zombie injuries have treatment"),zombie.has(C::ArmFracture) && zombie.treat(Care::Splint) && zombie.treat(Care::Antibiotics));
    return true;
}
#endif
