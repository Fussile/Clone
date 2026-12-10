#include "SurvivalImpact.h"
#include "SurvivalThreat.h"
#include "SurvivalInjuries.h"
#include "SurvivalPharmacology.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include <random>
#include "SurvivalAmmo.h"
#include "SurvivalWheelDirection.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalAmmoWheelTest, "Survival.UI.AmmoWheelDirections",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalAmmoWheelTest::RunTest(const FString&)
{
    using namespace SurvivalWheelDirection;
    using Family = SurvivalImpact::Family;
    for (Family Kind : {Family::Pistol, Family::Magnum, Family::Carbine, Family::HeavyRifle, Family::Massive, Family::Shotgun})
    {
        int32 Count = 0;
        for (const auto& Option : AmmoLoads) Count += Option.Family == Kind;
        TestEqual(TEXT("Compatible loads in the catalogue"), Count, Kind == Family::Massive ? 4 : 3);
        for (int32 Slot=0; Slot<Count; ++Slot)
        {
            const auto Direction = Icon(Slot,Count);
            const Point Flick = Move({}, {Direction.X*1000., Direction.Y*1000.});
            TestEqual(TEXT("Flick selects the displayed icon"),Nearest(Flick,Count),Slot);
            TestEqual(TEXT("Returning to centre clears selection"),Nearest(Move(Flick,{-Flick.X,-Flick.Y}),Count),INDEX_NONE);
        }
    }
    TestEqual(TEXT("Resting mouse movement stays neutral"),Nearest({3.,2.},3),INDEX_NONE);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalCombatBalance, "Survival.Combat.HealthAndEncounters",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalCombatBalance::RunTest(const FString&)
{
    using namespace SurvivalImpact;
    for (Family Type : {Family::Pistol, Family::Magnum, Family::Carbine, Family::HeavyRifle, Family::Massive, Family::Shotgun})
    {
        const float Start=ShotBase(Type,1,1,1,1);
        TestTrue(TEXT("Quality spans 25 percent"), FMath::IsNearlyEqual(ShotBase(Type,999,1,1,1), Start*1.25f));
        TestTrue(TEXT("All damage bonuses together cap at 60 percent"), FMath::IsNearlyEqual(ShotBase(Type,999,3,3,2), Start*1.6f));
    }
    const auto Hit = [](Load Ammo, int Armor) { return Damage(Ammo, Zone::Torso, Armor, 100); };
    TestTrue(TEXT("HP leads on exposed hits"), Hit(Load::HP, 0) > Hit(Load::FMJ, 0));
    TestTrue(TEXT("AP leads against equipped armor"), Hit(Load::AP, 2) > Hit(Load::FMJ, 2) && Hit(Load::FMJ, 2) > Hit(Load::HP, 2));
    TestTrue(TEXT("Protection is localized"), Region(.8, 0) == Zone::Head && Region(0, 0) == Zone::Torso && Region(-.7, 0) == Zone::Limb);
    TestTrue(TEXT("Only incendiary variants ignite"), Burns(Load::APIHE) && Burns(Load::API) && Burns(Load::Incendiary) && !Burns(Load::AP));

    using SurvivalPharma::Effect;
    SurvivalPharma::State Effects;
    TestTrue(TEXT("Hunger starts strictly below 35"), Effects.hungry(34.99f) && !Effects.hungry(35));
    Effects.start(Effect::Cigarettes);
    TestTrue(TEXT("Smoking moves the boundary to 20"), Effects.hungry(19.99f) && !Effects.hungry(20));
    Effects.start(Effect::Amphetamines);
    Effects.start(Effect::Vicodin);
    TestTrue(TEXT("Timed proficiency and HP recovery"), Effects.weaponProficiency() > 1 && Effects.healthRecovery(10) > 1);
    Effects.advance(149);
    TestTrue(TEXT("Healing stops at expiry during a long tick"), Effects.healthRecovery(10) == Effects.healthRecovery(1));
    Effects.advance(2);
    TestTrue(TEXT("Temporary effects expire"), Effects.weaponProficiency() == 1 && Effects.healthRecovery(10) == 0 && Effects.hungry(25));

    using C = SurvivalInjury::Condition;
    SurvivalInjury::State Wounds;
    Wounds.blood = 45;
    Wounds.give(C::Concussion, 30);
    Wounds.give(C::Shock, 30);
    const auto Miss = [] { return 1.f; };
    Wounds.advance(1, false, false, Miss);
    TestTrue(TEXT("Low blood pressure develops"), Wounds.has(C::Hypotension));
    Wounds.advance(1, false, false, Miss, true, true, true);
    TestTrue(TEXT("Treatment changes all three conditions"), !Wounds.has(C::Hypotension) && Wounds.time(C::Concussion) == 26 && Wounds.time(C::Shock) == 27);
    Wounds.advance(1, false, false, Miss);
    TestTrue(TEXT("Low blood pressure can return"), Wounds.has(C::Hypotension));
    SurvivalInjury::State Sober, Drinking;
    const auto Roll = [] { return .35f; };
    Sober.strike(SurvivalInjury::Source::Blunt, SurvivalInjury::Zone::Head, SurvivalInjury::Protection::None, 10, 1, Roll);
    Drinking.strike(SurvivalInjury::Source::Blunt, SurvivalInjury::Zone::Head, SurvivalInjury::Protection::None, 10, 1, Roll, false, .72f);
    TestTrue(TEXT("Beer can prevent a blunt injury"), Sober.has(C::Concussion) && !Drinking.has(C::Concussion));

    using namespace SurvivalThreat;
    const int StartingValue = PlayerValue(1, 0, 0);
    TestTrue(TEXT("Level, ranks and gear each raise threat"), PlayerValue(10, 0, 0) > StartingValue && PlayerValue(1, 10, 0) > StartingValue && PlayerValue(1, 0, 1000) > StartingValue);
    std::mt19937 Random(713);
    const auto Sample = [&] { return std::generate_canonical<float, 24>(Random); };
    int ArmorCounts[3]{}, Kinds[4]{};
    bool Affordable = true, HoundsUnarmored = true;
    for (int i = 0; i < 20000; ++i)
    {
        const int Budget = 4 + i % 35;
        const Member Enemy = Choose(Budget, 3, Sample);
        Affordable &= Enemy.cost() <= Budget;
        HoundsUnarmored &= Enemy.kind != 2 || Enemy.armor == 0;
        ++ArmorCounts[Enemy.armor == 3 ? 2 : Enemy.armor != 0 ? 1 : 0];
        ++Kinds[Enemy.kind];
    }
    TestTrue(TEXT("Encounter rolls respect budget and anatomy"), Affordable && HoundsUnarmored);
    TestTrue(TEXT("Multiple pieces are uncommon"), ArmorCounts[2] > 0 && ArmorCounts[1] > 3 * ArmorCounts[2] && ArmorCounts[0] > 2 * ArmorCounts[1]);
    TestTrue(TEXT("Common enemies dominate a varied roster"), Kinds[0] > Kinds[3] && Kinds[1] > 0 && Kinds[2] > 0 && Kinds[3] > 0);
    return true;
}
#endif
