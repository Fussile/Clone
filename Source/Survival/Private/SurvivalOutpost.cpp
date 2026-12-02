#include "SurvivalOutpost.h"

#include "Components/SceneComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "SurvivalCharacter.h"
#include "SurvivalResident.h"

ASurvivalOutpost::ASurvivalOutpost()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Site")));
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 1.5f;
}

void ASurvivalOutpost::Tick(float Dt)
{
    Super::Tick(Dt);
    if (GetNetMode() == NM_Client || Profile < 0 || Profile > 8)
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
    const int32 Count = bTrader ? 1 : (bPatrol ? 1 : 2) + (Stage >= 4 ? 1 : 0);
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
        if (Nearest > FMath::Square(14500.) || (Slot >= Count && State.Stage == 0)) continue;
        const int32 SpawnStage = State.Stage ? State.Stage : Stage;
        const int32 Loadout = bTrader ? Profile : 6 + ((Profile - 6 + Slot + (bPatrol ? 2 : 0)) % 4);
        const FVector Pos = GetActorLocation() + FVector(Slot * 150., bTrader ? 0. : 220., 0.);
        if (auto* NPC = ASurvivalResident::SpawnAt(*GetWorld(), Pos, Loadout, SpawnStage, State.Health))
        {
            State.Resident = NPC;
            State.Stage = SpawnStage;
        }
    }
}
