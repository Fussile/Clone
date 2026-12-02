#pragma once

#include "GameFramework/PlayerController.h"
#include "Engine/NetSerialization.h"
#include "SurvivalPlayerController.generated.h"

UCLASS()
class ASurvivalPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    UFUNCTION(Client,Unreliable)
    void ClientSpatialSound(uint8 Event,FVector_NetQuantize10 At,float Pitch);
    UFUNCTION(Exec)
    void SetTimeOfDay(float Hour);
    UFUNCTION(Exec)
    void SetSurvivalDay(int32 Day);
    UFUNCTION(Exec)
    void SetSeason(const FString& Season);
    UFUNCTION(Exec)
    void SetWeather(const FString& Weather);
    UFUNCTION(Exec)
    void ShovelSnow();
};
