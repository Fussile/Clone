#include "SurvivalAccessModule.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPassengerLiftTest, "Survival.Building.UnpoweredElevator",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPassengerLiftTest::RunTest(const FString&)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false);
    auto* Lift=World->SpawnActor<ASurvivalAccessModule>();
    if (!TestNotNull(TEXT("Spawned elevator"),Lift)) { World->DestroyWorld(false); return false; }
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    Lift->ConfigureAccess(ESurvivalAccessType::ElevatorShaft,4,365.f,nullptr);
    Lift->DispatchBeginPlay();
    UStaticMeshComponent* Platform=nullptr;
    UInstancedStaticMeshComponent* Gates=nullptr;
    TInlineComponentArray<UStaticMeshComponent*> Components(Lift);
    for (auto* Part : Components)
    {
        if (Part->GetName()==TEXT("Passenger platform")) Platform=Part;
        if (Part->GetName()==TEXT("Landing gates")) Gates=Cast<UInstancedStaticMeshComponent>(Part);
    }
    auto* Cabin=Components.FindByPredicate([](UStaticMeshComponent* Part){ return Part->GetName()==TEXT("Passenger cabin"); });
    TestTrue(TEXT("Car has its own enclosure"),Cabin && CastChecked<UInstancedStaticMeshComponent>(*Cabin)->GetInstanceCount()>=4);
    if (TestNotNull(TEXT("Cabin floor"),Platform) && TestNotNull(TEXT("Landing gates"),Gates))
    {
        TestFalse(TEXT("Unpowered car has no motion tick"),Lift->PrimaryActorTick.bCanEverTick);
        TestEqual(TEXT("Car is parked in the pit"),Platform->GetRelativeLocation().Z,-6.);
        TestEqual(TEXT("Each storey has a door"),Gates->GetInstanceCount(),4);
        for (int32 I=0; I<Gates->GetInstanceCount(); ++I)
        {
            FTransform Door;
            Gates->GetInstanceTransform(I,Door);
            TestTrue(TEXT("Landing door is closed"),Door.GetLocation().Equals(FVector(0,128,I*365+108),.1));
        }
    }
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
