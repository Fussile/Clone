#pragma once

#include "GameFramework/Actor.h"
#include "SurvivalOutpost.generated.h"

class ASurvivalResident;
class UInstancedStaticMeshComponent;
class UStaticMesh;

UCLASS()
class ASurvivalOutpost : public AActor
{
    GENERATED_BODY()
public:
    ASurvivalOutpost();
    UPROPERTY(EditAnywhere, Category="Settlement", meta=(ClampMin="0", ClampMax="12"))
    int32 Profile = 0;
    UPROPERTY(EditAnywhere, Category="Settlement")
    bool bPatrol = false;
    UFUNCTION(BlueprintCallable, Category="Settlement")
    void ConfigurePerimeter(UStaticMesh* Barrier, UStaticMesh* RazorWire,
        const TArray<FTransform>& Panels, const TArray<FTransform>& Crests);
    virtual void Tick(float DeltaSeconds) override;
private:
    struct FSlot
    {
        TWeakObjectPtr<ASurvivalResident> Resident;
        int32 Health = INDEX_NONE;
        int32 Stage = 0;
        int32 Loadout=0;
        uint8 Outfit=0;
        int32 Cost=0;
    };
    FSlot Slots[18];
    UPROPERTY(VisibleAnywhere, Category="Settlement")
    TObjectPtr<UInstancedStaticMeshComponent> Walls;
    UPROPERTY(VisibleAnywhere, Category="Settlement")
    TObjectPtr<UInstancedStaticMeshComponent> Wire;
};
