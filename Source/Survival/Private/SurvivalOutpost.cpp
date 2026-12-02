#include "SurvivalOutpost.h"

#include "Components/SceneComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "SurvivalCharacter.h"
#include "SurvivalResident.h"

ASurvivalOutpost::ASurvivalOutpost()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Site")));
    Walls = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("CampWalls"));
    Walls->SetupAttachment(GetRootComponent());
    Walls->SetCollisionProfileName(TEXT("BlockAll"));
    Wire = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("CampWire"));
    Wire->SetupAttachment(GetRootComponent());
    Wire->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 1.5f;
}

void ASurvivalOutpost::ConfigurePerimeter(UStaticMesh* Barrier, UStaticMesh* RazorWire,
    const TArray<FTransform>& Panels, const TArray<FTransform>& Crests)
{
#if WITH_EDITOR
    Modify();
    Walls->Modify();
    Wire->Modify();
#endif
    Walls->SetStaticMesh(Barrier);
    Wire->SetStaticMesh(RazorWire);
    Walls->ClearInstances();
    Wire->ClearInstances();
    Walls->AddInstances(Panels, false, false, false);
    Wire->AddInstances(Crests, false, false, false);
}

void ASurvivalOutpost::Tick(float Dt)
{
    Super::Tick(Dt);
    if (GetNetMode() == NM_Client || Profile < 0 || Profile > 12)
    {
        SetActorTickEnabled(false);
        return;
    }
    double Nearest = TNumericLimits<double>::Max();
    ASurvivalCharacter* Visitor = nullptr;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* Player = It->IsValid() ? Cast<ASurvivalCharacter>(It->Get()->GetPawn()) : nullptr;
        if (!Player || Player->GetHealthPoints() <= 0) continue;
        const double D = FVector::DistSquared(Player->GetActorLocation(), GetActorLocation());
        if (D < Nearest) { Nearest = D; Visitor = Player; }
    }
    const int32 Stage = Visitor ? Visitor->RaiderStage() : 1;
    const bool bTrader = Profile < 6;
    const int32 Count = bTrader ? 1 : bPatrol ? (Stage >= 4 ? 2 : 1) :
        Profile >= 11 ? 11 + Stage : 6;
    int32 SpawnBudget = 4;
    for (int32 Slot = 0; Slot < UE_ARRAY_COUNT(Slots); ++Slot)
    {
        FSlot& State = Slots[Slot];
        if (auto* NPC = State.Resident.Get())
        {
            if (Nearest > FMath::Square(20000.))
            {
                State.Health = NPC->HealthRemaining();
                State.Resident.Reset();
                NPC->Destroy();
            }
            continue;
        }
        // A cleared slot stays cleared across streaming and return visits during this session.
        if (State.Health == 0 || State.Resident.IsStale()) continue;
        if (!SpawnBudget || Nearest > FMath::Square(14500.) || (Slot >= Count && State.Stage == 0)) continue;
        const int32 SpawnStage = State.Stage ? State.Stage : Stage;
        const int32 Loadout = bTrader ? Profile : 6 + ((Profile - 6 + Slot + (bPatrol ? 2 : 0)) % 4);
        // Separate home positions avoid a single row of capsules and the camp furniture.
        const int32 Columns = Profile >= 11 ? 6 : 3;
        const FVector Offset = bTrader ? FVector::ZeroVector : bPatrol ? FVector(180.*Slot,0,0) :
            FVector((Slot % Columns - (Columns-1)*.5)*325., 300.+(Slot/Columns)*280., 0.);
        const FVector Pos = GetActorLocation() + Offset;
        const uint8 Outfit = (Slot + 5*Profile + (bPatrol ? 4 : 0)) % 12;
        if (auto* NPC = ASurvivalResident::SpawnAt(*GetWorld(), Pos, Loadout, Outfit, SpawnStage, State.Health))
        {
            State.Resident = NPC;
            State.Stage = SpawnStage;
            --SpawnBudget;
        }
    }
}
