#pragma once
#include "Components/ActorComponent.h"
#include "SurvivalSnowSurface.generated.h"

class UProceduralMeshComponent;
class ASurvivalWorldState;

UCLASS()
class USurvivalSnowSurface : public UActorComponent
{
    GENERATED_BODY()
public:
    void Update(const FVector& Eye, ASurvivalWorldState& Climate);
    void Invalidate(FIntPoint Cell);
private:
    struct FTile { int32 Section; double Refresh; TArray<uint8> Exposure; };
    void UpdateTerrainMask();
    UPROPERTY(Transient) TObjectPtr<class UTexture2D> TerrainMask;
    TArray<uint8> PreviousMask;
    double NextMaskUpdate=0.;
    double NextLandscapeBind=0.;
    TMap<FIntPoint,FTile> Tiles;
    TArray<int32> Free;
    int32 Next=0;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Mesh;
};
