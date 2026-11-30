#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurvivalGroundCover.generated.h"

class UInstancedStaticMeshComponent;
class ULandscapeGrassType;
class UStaticMesh;

// Near-field cover is local scenery. Each client grounds its own tiles on streamed collision.
UCLASS()
class ASurvivalGroundCover : public AActor
{
    GENERATED_BODY()
public:
    ASurvivalGroundCover();
    virtual void Tick(float Seconds) override;
#if WITH_EDITOR
    virtual bool ShouldTickIfViewportsOnly() const override;
    virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

    UPROPERTY(EditAnywhere, Category="Habitat") FVector2D ExtentCm = FVector2D::ZeroVector;
    UFUNCTION(BlueprintCallable, Category="Habitat")
    bool LoadHabitatMask(const FString& FileName, int32 Resolution);
    UPROPERTY(EditAnywhere, Category="Habitat") TObjectPtr<UStaticMesh> NearTurf;
    UPROPERTY(EditAnywhere, Category="Habitat") TObjectPtr<UStaticMesh> FarTurf;
    UPROPERTY(EditAnywhere, Category="Habitat") TObjectPtr<ULandscapeGrassType> Grass;
    UPROPERTY(EditAnywhere, Category="Habitat") TObjectPtr<ULandscapeGrassType> Understory;
    UPROPERTY(EditAnywhere, Category="Habitat") TObjectPtr<ULandscapeGrassType> Flowers;

private:
    UPROPERTY() int32 MaskSize = 0;
    UPROPERTY() TArray<uint8> HabitatMap;
    struct FTile
    {
        TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Components;
        bool bDense = false;
        double RetryAt = 0.;
    };
    TMap<FIntPoint, FTile> Tiles;
    void Plant(FIntPoint Key, FTile& Tile, bool bDense);
    static void Clear(FTile& Tile);
};
