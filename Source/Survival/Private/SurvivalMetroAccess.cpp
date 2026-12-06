#include "SurvivalMetroAccess.h"
#include "Components/CapsuleComponent.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

bool ASurvivalMetroAccess::Use(ACharacter& Passenger)
{
    UWorld* World = GetWorld();
    if (!World || World->GetNetMode() != NM_Standalone) return false;

    const FString InstanceName = TEXT("CrossroadsMetroTransit");
    ULevelStreaming* Stream = UGameplayStatics::GetStreamingLevel(this, FName(*InstanceName));
    if (bEntrance)
    {
        if (!Stream)
        {
            bool bSuccess = false;
            Stream = ULevelStreamingDynamic::LoadLevelInstance(this, TEXT("/Game/Maps/L_CrossroadsMetro"),
                FVector::ZeroVector, FRotator::ZeroRotator, bSuccess, InstanceName, nullptr, false);
            if (!bSuccess || !Stream) return false;
        }
        Stream->SetShouldBeLoaded(true);
        Stream->SetShouldBeVisible(true);
        World->FlushLevelStreaming(EFlushLevelStreamingType::Full);
        if (!Stream->IsLevelVisible()) return false;
    }

    // Confirm a supporting floor in the destination world before moving the pawn.
    FHitResult Floor;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(MetroLanding), false, &Passenger);
    const bool bFloor = World->LineTraceSingleByChannel(Floor, Arrival + FVector(0,0,90),
        Arrival - FVector(0,0,280), ECC_Visibility, Query) && Floor.ImpactNormal.Z > .7;
    const FVector Feet = Floor.ImpactPoint + FVector(0,0,Passenger.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+3);
    const bool bMoved = bFloor && Passenger.TeleportTo(Feet, Passenger.GetActorRotation());
    if (bMoved)
    {
        Passenger.GetCharacterMovement()->StopMovementImmediately();
        if (bEntrance) Passenger.Tags.AddUnique(TEXT("CrossroadsMetroPassenger"));
        else Passenger.Tags.Remove(TEXT("CrossroadsMetroPassenger"));
    }
    if (Stream && ((bMoved && !bEntrance) || (!bMoved && bEntrance)))
    {
        Stream->SetShouldBeVisible(false);
        Stream->SetShouldBeLoaded(false);
    }
    return bMoved;
}
