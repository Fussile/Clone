#include "SurvivalStation.h"
#include "SurvivalBuildChunk.h"
#include "SurvivalFauna.h"
#include "SurvivalFuel.h"
#include "SurvivalSupplyCrate.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalWorkshopCatalogTest, "Survival.Workshop.RecipeGates",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalWorkshopCatalogTest::RunTest(const FString& Parameters)
{
    using I = ESurvivalItem;
    TestTrue(TEXT("Printer accepts the optional power supply"), ASurvivalStation::Slots(I::Printer).Contains(I::PowerSupply));
    bool HasRefinery=false;
    int32 CleanRoutes = 0;
    for (const auto& Recipe : GetSurvivalRecipes())
    {
        if (Recipe.Module != I::None)
            TestTrue(TEXT("Required module fits the recipe station"), ASurvivalStation::Slots(Recipe.Station).Contains(Recipe.Module));
        if (Recipe.RequiredTraining != ETraining::Count)
            TestTrue(TEXT("Training is available"), GetTrainingInfo(Recipe.RequiredTraining).bAvailable);
        for (const auto& Ingredient : Recipe.Ingredients)
            TestTrue(TEXT("Nonempty, positive ingredient"), Ingredient.Count > 0 && Ingredient.Item != I::None);
        if (Recipe.Station == I::Printer)
        {
            TestTrue(TEXT("Printer outputs depend on filament and work without an expansion"), Recipe.Module == I::None &&
                Recipe.Ingredients.ContainsByPredicate([](const auto& Input){ return Input.Item == I::Filament || Input.Item == I::ToughFilament; }));
        }
        if (Recipe.Output==I::Benzine && Recipe.Station==I::ChemSet)
            HasRefinery=Recipe.Ingredients.ContainsByPredicate([](const auto& Part){ return Part.Item==I::RawBenzine && Part.Count==1; });
        if (Recipe.Output != I::Water) continue;
        ++CleanRoutes;
        TestTrue(TEXT("Purification requires a heat source and a pot"),
            (Recipe.Station == I::ChemSet && Recipe.RequiredTool == I::Pot) ||
            ((Recipe.Station == I::Campfire || Recipe.Station == I::Stove) && Recipe.Module == I::Pot));
    }
    TestTrue(TEXT("Chemistry set refines salvaged benzine"), HasRefinery);
    float CleanTank=10.f, CleanRaw=0.f, DirtyTank=10.f, DirtyRaw=10.f;
    const auto Clean=SurvivalFuel::Consume(CleanTank,CleanRaw,2.f);
    const auto Dirty=SurvivalFuel::Consume(DirtyTank,DirtyRaw,2.f);
    TestEqual(TEXT("Raw benzine costs more per unit of work"), DirtyTank, 7.f);
    TestEqual(TEXT("Refined benzine burn"), CleanTank, 8.f);
    TestEqual(TEXT("Raw fuel triples engine wear"), Dirty.Wear, Clean.Wear*3.f);
    TestEqual(TEXT("Bird needs two knife hits"), SurvivalFauna::CarcassHealth(SurvivalFauna::Species::Dove),30);
    TestEqual(TEXT("Bear carcass withstands six knife hits"), SurvivalFauna::CarcassHealth(SurvivalFauna::Species::Bear),105);
    TestEqual(TEXT("Two water inputs at three stations"), CleanRoutes, 6);
    TestTrue(TEXT("Cloth only modestly reduces contamination"),
        SurvivalWaterIllnessChance(I::RawWater) > SurvivalWaterIllnessChance(I::StrainedWater) &&
        SurvivalWaterIllnessChance(I::StrainedWater) >= .6f);
    TestEqual(TEXT("Purified water has zero illness risk"), SurvivalWaterIllnessChance(I::Water), 0.f);
    FSurvivalProgression Learner;
    for (auto Skill : {ETraining::Workbench, ETraining::Steelworking, ETraining::ChemistryStation})
    {
        TestTrue(TEXT("A fresh character can read a specialist manual"), Learner.CanReadGuide(Skill));
        Learner.ReadGuide(Skill);
        TestEqual(TEXT("The manual unlocks the matching recipes"), Learner.Rank(Skill), 1);
    }
    FSurvivalFinishedPiece Piece{};
    TestTrue(TEXT("Authored structures are excluded"), Piece.NextTier() == nullptr);
    Piece.Tier = 0;
    int32 Health = 35;
    for (auto Material : {I::Timber, I::Timber, I::ScrapIron, I::IronIngot, I::Steel})
    {
        const auto* Tier = Piece.NextTier();
        if (!TestNotNull(TEXT("Upgrade exists"), Tier)) return false;
        TestTrue(TEXT("Material and health progress"), Tier->Material == Material && Tier->Cost > 0 && Tier->HitPoints > Health);
        Health = Tier->HitPoints;
        ++Piece.Tier;
    }
    TestTrue(TEXT("Steel is the final tier"), Piece.NextTier() == nullptr);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomesteadStorageTest, "Survival.Building.PlayerStorage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHomesteadStorageTest::RunTest(const FString& Parameters)
{
    using I = ESurvivalItem;
    auto* World = UWorld::CreateWorld(EWorldType::Game,false);
    if (!TestNotNull(TEXT("Test world"),World)) return false;
    for (I Kind : {I::SmallBox,I::StorageCrate,I::Locker})
    {
        auto* Box = World->SpawnActor<ASurvivalSupplyCrate>();
        if (!TestNotNull(TEXT("Storage actor"),Box)) break;
        Box->InitializeStorage(Kind);
        const int32 Slots = Kind==I::SmallBox ? 8 : Kind==I::StorageCrate ? 16 : 32;
        TestEqual(TEXT("Storage capacity"),Box->GetSlots().Num(),Slots);
        FSurvivalLootSlot Meat;
        Meat.ItemId=static_cast<uint8>(I::RawMeat);
        Meat.Count=12;
        TestTrue(TEXT("Deposit in last slot"),Box->Deposit(Slots-1,Meat));
        TestFalse(TEXT("Overflow rejected in full stack"),Box->Deposit(Slots-1,Meat));
        TestFalse(TEXT("Capacity enforced"),Box->Deposit(Slots,Meat));
        Box->SetLootCycle(777,nullptr);
        TestEqual(TEXT("World refresh preserves inventory"),Box->GetSlots()[Slots-1].Count,12);
        Box->MoveLoot(Slots-1,0,true);
        const auto Taken=Box->TakeLoot({0,Slots-1,0});
        TestTrue(TEXT("Split and repeated indices conserve items"),
            Taken.Num()==2 && Taken[0].Count==6 && Taken[1].Count==6 && !Box->HasSupplies());
        TestFalse(TEXT("Empty storage remains usable"),Box->IsDepleted());
        FSurvivalLootSlot Gun;
        Gun.ItemId=static_cast<uint8>(I::Rifle);
        Gun.Count=1;
        Gun.StoredAmmo=2;
        Gun.StoredLoad=static_cast<uint8>(I::HeavyRifleAP);
        Gun.InstalledMods=4;
        Gun.StoredParts={12,0,29,4};
        TestTrue(TEXT("Deposit incomplete weapon"),Box->Deposit(0,Gun));
        const auto Weapon=Box->TakeLoot({0});
        TestTrue(TEXT("Stored load and missing parts survive withdrawal"),Weapon.Num()==1 &&
            Weapon[0].StoredAmmo==2 && Weapon[0].StoredLoad==Gun.StoredLoad &&
            Weapon[0].StoredParts==Gun.StoredParts && Weapon[0].InstalledMods==4);
        Box->Destroy();
    }
    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWildlifeYieldTest, "Survival.Fieldcraft.CarcassYields",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWildlifeYieldTest::RunTest(const FString& Parameters)
{
    using namespace SurvivalFauna;
    for (int32 N=0; N<static_cast<int>(Species::Count); ++N)
    {
        const auto Kind=static_cast<Species>(N);
        int32 Full=0, Rough=0;
        for (int32 P=0; P<static_cast<int>(Harvest::Count); ++P)
        {
            Full+=Yield(Kind,static_cast<Harvest>(P),true);
            Rough+=Yield(Kind,static_cast<Harvest>(P),false);
        }
        TestTrue(TEXT("Every body can be cut with an axe and yields more with a hunting knife"),Full>Rough && Rough>0);
        TestTrue(TEXT("Only zombies yield infected tissue"),(Yield(Kind,Harvest::Tissue,true)>0)==(Kind==Species::Zombie));
    }
    TestEqual(TEXT("Zombies yield no game meat"),Yield(Species::Zombie,Harvest::Meat,true),0);
    TestTrue(TEXT("Bear yields both hide and fur"),Yield(Species::Bear,Harvest::Hide,true)>0 && Yield(Species::Bear,Harvest::Fur,true)>0);
    return true;
}
#endif
