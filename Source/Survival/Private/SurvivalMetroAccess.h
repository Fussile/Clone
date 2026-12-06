#pragma once

#include "Engine/StaticMeshActor.h"
#include "SurvivalMetroAccess.generated.h"

class ACharacter;

UCLASS()
class ASurvivalMetroAccess : public AStaticMeshActor
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category="Metro")
    FVector Arrival = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category="Metro")
    FString AccessLabel;

    UPROPERTY(EditAnywhere, Category="Metro")
    bool bEntrance = true;

    bool Use(ACharacter& Passenger);
};
