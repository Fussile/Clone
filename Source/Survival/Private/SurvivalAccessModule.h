#pragma once

#include "GameFramework/Actor.h"
#include "SurvivalAccessModule.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;

UENUM(BlueprintType)
enum class ESurvivalAccessType : uint8 { SwitchbackStair, FireEscape, ElevatorShaft };

// The actor origin is the centre of the base. Local +Y faces the adjoining building.
UCLASS()
class ASurvivalAccessModule : public AActor
{
    GENERATED_BODY()

public:
    ASurvivalAccessModule();
    virtual void OnConstruction(const FTransform& Transform) override;

    UFUNCTION(BlueprintCallable, Category="Building")
    void ConfigureAccess(ESurvivalAccessType Type, int32 Floors, float FloorHeightCm, UMaterialInterface* Finish);

    virtual void BeginPlay() override;
    bool IsLift() const { return AccessType==ESurvivalAccessType::ElevatorShaft; }

private:
    void BuildCabin();
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UStaticMeshComponent> Platform;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UInstancedStaticMeshComponent> Gates;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UInstancedStaticMeshComponent> Cabin;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UInstancedStaticMeshComponent> Pieces;
    UPROPERTY(EditAnywhere, Category="Building")
    ESurvivalAccessType AccessType = ESurvivalAccessType::SwitchbackStair;
    UPROPERTY(EditAnywhere, Category="Building", meta=(ClampMin="1", ClampMax="80"))
    int32 Storeys = 1;
    UPROPERTY(EditAnywhere, Category="Building", meta=(ClampMin="260", ClampMax="600"))
    float StoreyHeight = 365.f;
};
