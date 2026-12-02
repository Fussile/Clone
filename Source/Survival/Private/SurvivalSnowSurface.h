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
    struct FTile { int32 Section; double Refresh; };
    TMap<FIntPoint,FTile> Tiles;
    TArray<int32> Free;
    int32 Next=0;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Mesh;
};
