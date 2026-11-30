#include "SurvivalGroundCover.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "LandscapeGrassType.h"
#include "LandscapeProxy.h"
#include "Misc/FileHelper.h"

namespace
{
    constexpr float TileSize = 1200.f;
    constexpr int32 Radius = 8;
}

ASurvivalGroundCover::ASurvivalGroundCover()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("HabitatOrigin"));
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = .032f;
    PrimaryActorTick.bAllowTickOnDedicatedServer = false;
}

bool ASurvivalGroundCover::LoadHabitatMask(const FString& FileName, int32 Resolution)
{
#if WITH_EDITOR
    TArray<uint8> Pixels;
    if (Resolution <= 0 || Resolution > 8192 || !FFileHelper::LoadFileToArray(Pixels, *FileName) ||
        Pixels.Num() != Resolution*Resolution*3) return false;
    Modify();
    HabitatMap = MoveTemp(Pixels);
    MaskSize = Resolution;
    MarkPackageDirty();
    return true;
#else
    return false;
#endif
}

void ASurvivalGroundCover::Clear(FTile& Tile)
{
    for (auto& Weak : Tile.Components)
        if (UInstancedStaticMeshComponent* Comp = Weak.Get()) Comp->DestroyComponent();
    Tile.Components.Reset();
}

void ASurvivalGroundCover::Plant(FIntPoint Key, FTile& Tile, bool bDense)
{
    const FVector Origin = GetActorLocation();
    const FVector Base = Origin + FVector(Key.X * TileSize, Key.Y * TileSize, 0);
    FRandomStream Random(HashCombineFast(GetTypeHash(Key.X), GetTypeHash(Key.Y)));
    TMap<UStaticMesh*, TArray<FTransform>> Plants;
    const ULandscapeGrassType* GrassTypes[] = {Grass.Get(), Understory.Get(), Flowers.Get()};
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CrossroadsGroundCover), false, this);
    bool bMissingTerrain = false;
    // Stratification keeps meadow turf continuous. Sparse accent plants use the same exact root test.
    for (int32 Layer = 0; Layer < (bDense ? 3 : 1); ++Layer)
    {
        const ULandscapeGrassType* Type = GrassTypes[Layer];
        if (!Type || Type->GrassVarieties.IsEmpty()) continue;
        // Share one mesh per habitat per tile; neighbouring tiles select other variants.
        UStaticMesh* Mesh = Type->GrassVarieties[Random.RandRange(0,Type->GrassVarieties.Num()-1)].GrassMesh;
        if (!Mesh) continue;
        const FBox Bounds = Mesh->GetBoundingBox();
        const FVector Size = Bounds.GetSize();
        const float Coverage = FMath::Clamp(6400. / FMath::Max(1., Size.X*Size.Y), .12, 1.);
        const int32 Across = Layer == 0 ? 30 : Layer == 1 ? 8 : 6;
        const int32 Spacing = bDense ? 1 : 3;
        const int32 LayerSeed = Random.GetUnsignedInt();
        for (int32 J = 0; J < Across; J += Spacing)
        for (int32 I = 0; I < Across; I += Spacing)
        {
            FRandomStream PointRandom(HashCombineFast(LayerSeed, J*Across+I));
            const double X = Base.X + TileSize * (I + PointRandom.FRand()) / Across;
            const double Y = Base.Y + TileSize * (J + PointRandom.FRand()) / Across;
            const int32 U = FMath::FloorToInt((X-Origin.X)*MaskSize/ExtentCm.X);
            const int32 V = FMath::FloorToInt((Y-Origin.Y)*MaskSize/ExtentCm.Y);
            if (U < 0 || V < 0 || U >= MaskSize || V >= MaskSize) continue;
            const int32 Weight = HabitatMap[(V*MaskSize+U)*3+Layer];
            if (PointRandom.FRand() * 255.f >= Weight * (Layer == 0 ? Coverage : 1.f)) continue;
            const float Scale = PointRandom.FRandRange(.90f, 1.22f);
            const float Yaw = PointRandom.FRandRange(0.f, 360.f);
            FHitResult Hit;
            if (!GetWorld()->LineTraceSingleByObjectType(Hit, FVector(X,Y,Origin.Z+50000.),
                    FVector(X,Y,Origin.Z-50000.), FCollisionObjectQueryParams(ECC_WorldStatic), Query))
            {
                bMissingTerrain = true;
                continue;
            }
            if (!Cast<ALandscapeProxy>(Hit.GetActor()) || Hit.ImpactNormal.Z < .78) continue;
            const FQuat Rotation = FQuat(Hit.ImpactNormal, FMath::DegreesToRadians(Yaw)) *
                FQuat::FindBetweenNormals(FVector::UpVector, Hit.ImpactNormal);
            const FVector Root = Hit.ImpactPoint - Base - Hit.ImpactNormal * (Bounds.Min.Z*Scale+1.5);
            Plants.FindOrAdd(Mesh).Emplace(Rotation, Root, FVector(Scale));
        }
    }
    // Keep partial tiles while waiting for adjacent partition cells, then replace them deterministically.
    Clear(Tile);
    for (auto& Pair : Plants)
    {
        auto* Comp = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient | RF_DuplicateTransient);
        Comp->SetMobility(EComponentMobility::Movable);
        Comp->SetupAttachment(RootComponent);
        Comp->SetRelativeLocation(Base - Origin);
        Comp->SetStaticMesh(Pair.Key);
        Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Comp->SetCanEverAffectNavigation(false);
        Comp->SetCastShadow(false);
        Comp->SetEvaluateWorldPositionOffset(false);
        Comp->SetCullDistances(7800, 9400);
        Comp->RegisterComponent();
        Comp->AddInstances(Pair.Value, false, false, false);
        Tile.Components.Add(Comp);
    }
    Tile.bDense = bDense;
    Tile.RetryAt = bMissingTerrain ? GetWorld()->GetTimeSeconds()+3.0 : 0.;
}

#if WITH_EDITOR
bool ASurvivalGroundCover::ShouldTickIfViewportsOnly() const
{
    return GetWorld() && GetWorld()->WorldType == EWorldType::Editor;
}

void ASurvivalGroundCover::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
    for (auto& Pair : Tiles) Clear(Pair.Value);
    Tiles.Reset();
    Super::PostEditChangeProperty(Event);
}
#endif

void ASurvivalGroundCover::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if (MaskSize <= 0 || HabitatMap.Num() != int64(MaskSize)*MaskSize*3 || ExtentCm.X <= 0. || ExtentCm.Y <= 0.) return;
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    FVector View;
    if (PC && PC->IsLocalController() && PC->PlayerCameraManager)
        View = PC->PlayerCameraManager->GetCameraLocation();
#if WITH_EDITOR
    else if (GetWorld()->WorldType == EWorldType::Editor && !GetWorld()->ViewLocationsRenderedLastFrame.IsEmpty())
        View = GetWorld()->ViewLocationsRenderedLastFrame[0];
#endif
    else return;
    const FVector Camera = View - GetActorLocation();
    const FIntPoint Center(FMath::FloorToInt(Camera.X/TileSize), FMath::FloorToInt(Camera.Y/TileSize));
    for (auto It = Tiles.CreateIterator(); It; ++It)
    {
        if ((It.Key()-Center).SizeSquared() > (Radius+2)*(Radius+2))
        {
            Clear(It.Value());
            It.RemoveCurrent();
        }
    }
    TArray<FIntPoint> Pending;
    const double Now = GetWorld()->GetTimeSeconds();
    for (int32 Y = -Radius; Y <= Radius; ++Y)
    for (int32 X = -Radius; X <= Radius; ++X)
    {
        if (X*X+Y*Y > Radius*Radius) continue;
        const FIntPoint Key = Center+FIntPoint(X,Y);
        const FTile* Existing = Tiles.Find(Key);
        const int32 Distance = X*X+Y*Y;
        if (!Existing || (!Existing->bDense && Distance <= 16) || (Existing->bDense && Distance > 25) ||
            (Existing->RetryAt > 0. && Existing->RetryAt <= Now)) Pending.Add(Key);
    }
    Pending.Sort([Center](FIntPoint A,FIntPoint B){ return (A-Center).SizeSquared() < (B-Center).SizeSquared(); });
    const double Deadline = FPlatformTime::Seconds()+.0015;
    for (int32 I = 0; I < FMath::Min(2,Pending.Num()); ++I)
    {
        FTile& Tile = Tiles.FindOrAdd(Pending[I]);
        Plant(Pending[I], Tile, (Pending[I]-Center).SizeSquared() <= (Tile.bDense ? 25 : 16));
        if (FPlatformTime::Seconds() >= Deadline) break;
    }
}
