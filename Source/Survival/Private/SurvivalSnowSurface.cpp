#include "SurvivalSnowSurface.h"
#include "SurvivalWorldState.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "LandscapeProxy.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

namespace { constexpr int32 SnowTileSide=8, SnowCellSize=ASurvivalWorldState::SnowCellCm, SnowTileSpan=SnowTileSide*SnowCellSize, SnowTileRadius=3; }

// A world-anchored repeating lookup. The shader samples it only inside the resident
// grid, so a cleared cell can never repeat in the distance or follow the camera.
void USurvivalSnowSurface::UpdateTerrainMask()
{
    constexpr int32 Resolution=128;
    const double Now=GetWorld()->GetTimeSeconds();
    if (Now<NextMaskUpdate) return;
    NextMaskUpdate=Now+.18;
    TArray<uint8> Data;
    Data.Init(255,Resolution*Resolution);
    for (const auto& Entry:Tiles)
    {
        if (Entry.Value.Exposure.Num()!=SnowTileSide*SnowTileSide) continue;
        for (int32 Y=0;Y<SnowTileSide;++Y) for (int32 X=0;X<SnowTileSide;++X)
        {
            const int32 U=(Entry.Key.X*SnowTileSide+X)&(Resolution-1);
            const int32 V=(Entry.Key.Y*SnowTileSide+Y)&(Resolution-1);
            Data[V*Resolution+U]=Entry.Value.Exposure[Y*SnowTileSide+X];
        }
    }
    if (!TerrainMask)
    {
        TerrainMask=UTexture2D::CreateTransient(Resolution,Resolution,PF_B8G8R8A8);
        TerrainMask->Filter=TF_Nearest;
        TerrainMask->SRGB=true;
    }
    if (PreviousMask!=Data)
    {
        auto& Mip=TerrainMask->GetPlatformData()->Mips[0];
        auto* Pixels=static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
        for (int32 I=0;I<Data.Num();++I)
        {
            const float Value=Data[I]/255.f;
            Pixels[I]=FLinearColor(Value,Value,Value,1.f).ToFColor(true);
        }
        Mip.BulkData.Unlock();
        TerrainMask->UpdateResource();
        PreviousMask=MoveTemp(Data);
    }
    if (Now>=NextLandscapeBind)
    {
        // Streaming proxies can arrive after winter starts.
        NextLandscapeBind=Now+2.;
        for (TActorIterator<ALandscapeProxy> It(GetWorld());It;++It)
            It->SetLandscapeMaterialTextureParameterValue(TEXT("LocalSnowExposure"),TerrainMask);
    }
}

void USurvivalSnowSurface::Invalidate(FIntPoint CellKey)
{
    FIntPoint Key(FMath::FloorToInt(double(CellKey.X)/SnowTileSide),FMath::FloorToInt(double(CellKey.Y)/SnowTileSide));
    if (auto* Tile=Tiles.Find(Key)) Tile->Refresh=-1.;
}

void USurvivalSnowSurface::Update(const FVector& Eye,ASurvivalWorldState& Climate)
{
    if (Climate.GetSnowDepth()<.25f)
    {
        if (Mesh && Tiles.Num()) { Mesh->ClearAllMeshSections(); Tiles.Reset(); Free.Reset(); Next=0; }
        return;
    }
    if (!Mesh)
    {
        Mesh=NewObject<UProceduralMeshComponent>(GetOwner());
        GetOwner()->AddInstanceComponent(Mesh);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->RegisterComponent();
    }
    const FIntPoint Center(FMath::FloorToInt(Eye.X/SnowTileSpan),FMath::FloorToInt(Eye.Y/SnowTileSpan));
    for (auto It=Tiles.CreateIterator(); It; ++It)
    {
        const FIntPoint D=It.Key()-Center;
        if (FMath::Max(FMath::Abs(D.X),FMath::Abs(D.Y))>SnowTileRadius)
        {
            Mesh->ClearMeshSection(It.Value().Section);
            Free.Add(It.Value().Section); It.RemoveCurrent();
        }
    }
    const double Now=GetWorld()->GetTimeSeconds();
    double Best=1.e20; FIntPoint Key=Center;
    for (int32 Y=-SnowTileRadius;Y<=SnowTileRadius;++Y) for (int32 X=-SnowTileRadius;X<=SnowTileRadius;++X)
    {
        const FIntPoint K=Center+FIntPoint(X,Y);
        auto* T=Tiles.Find(K);
        if (T && T->Refresh>Now) continue;
        const double Score=(T && T->Refresh>=0.? 1000.+T->Refresh-Now:0.)+X*X+Y*Y;
        if (Score<Best) { Best=Score; Key=K; }
    }
    UpdateTerrainMask();
    if (Best==1.e20) return;
    if (!Tiles.Contains(Key)) Tiles.Add(Key,{Free.Num()?Free.Pop():Next++,0.});
    FTile& Tile=Tiles.FindChecked(Key);
    Tile.Refresh=Now+2.;
    Tile.Exposure.Init(0,SnowTileSide*SnowTileSide);
    // One tile per frame. A top-down trace finds only the surface exposed to the sky.
    TArray<FVector> V,N; TArray<int32> I; TArray<FVector2D> UV;
    TArray<FLinearColor> Colors; TArray<FProcMeshTangent> Tangents;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(SnowSky),true);
    if (auto* PC=GetWorld()->GetFirstPlayerController()) Q.AddIgnoredActor(PC->GetPawn());
    FHitResult Grid[SnowTileSide+1][SnowTileSide+1];
    for (int32 Y=0;Y<=SnowTileSide;++Y) for (int32 X=0;X<=SnowTileSide;++X)
    {
        FVector P((Key.X*SnowTileSide+X)*SnowCellSize,(Key.Y*SnowTileSide+Y)*SnowCellSize,Eye.Z);
        auto& H=Grid[Y][X];
        if (GetWorld()->LineTraceSingleByChannel(H,P+FVector(0,0,100000),P-FVector(0,0,100000),ECC_Visibility,Q)
            && (Cast<APawn>(H.GetActor()) || Climate.IsUnderWater(H.ImpactPoint))) H.bBlockingHit=false;
    }
    for (int32 Y=0;Y<SnowTileSide;++Y) for (int32 X=0;X<SnowTileSide;++X)
    {
        const FVector P((Key.X*SnowTileSide+X+.5)*SnowCellSize,(Key.Y*SnowTileSide+Y+.5)*SnowCellSize,0);
        const float Depth=Climate.SnowAt(P);
        if (Depth<.25f) continue;
        const FHitResult* Corners[]={&Grid[Y][X],&Grid[Y+1][X],&Grid[Y+1][X+1],&Grid[Y][X+1]};
        bool Valid=true;
        for (auto* H:Corners)
            Valid &= H->bBlockingHit && H->ImpactNormal.Z>.65 && FMath::Abs(H->ImpactPoint.Z-Corners[0]->ImpactPoint.Z)<SnowCellSize*.85;
        if (!Valid) continue;
        // Only the highest exposed terrain receives landscape snow. Roofs use the
        // raised surface, leaving the ground below dry. Depth accounts for shoveling.
        if (Cast<ALandscapeProxy>(Corners[0]->GetActor()))
            Tile.Exposure[Y*SnowTileSide+X]=FMath::RoundToInt(255.*FMath::Clamp(Depth/Climate.GetSnowDepth(),0.f,1.f));
        const int32 Base=V.Num();
        for (auto* H:Corners)
        {
            V.Add(H->ImpactPoint+FVector(0,0,.8+Depth));
            N.Add(H->ImpactNormal);
            UV.Add(FVector2D(H->ImpactPoint.X,H->ImpactPoint.Y)/135.);
            Colors.Add(FLinearColor(1,1,1,FMath::Clamp(Depth/5.f,0.f,1.f)));
        }
        I.Append({Base,Base+1,Base+2,Base,Base+2,Base+3});
    }
    if (!I.Num()) { Mesh->ClearMeshSection(Tile.Section); return; }
    Mesh->CreateMeshSection_LinearColor(Tile.Section,V,I,N,UV,Colors,Tangents,false,false);
    Mesh->SetMaterial(Tile.Section,Climate.GetSnowMaterial());
}
