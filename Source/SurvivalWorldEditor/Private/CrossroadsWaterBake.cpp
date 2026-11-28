#include "CrossroadsWorldBake.h"

#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "WaterSplineComponent.h"
#include "WaterSplineMetadata.h"

bool UCrossroadsWorldBake::ConfigureWaterSpline(AActor* Body, const TArray<FVector>& WorldPoints,
    const TArray<float>& DepthsCm, float HalfWidthCm)
{
    AWaterBody* Water = Cast<AWaterBody>(Body);
    const bool bLake = HalfWidthCm == 0.f;
    if (!Water || WorldPoints.Num() < (bLake ? 3 : 2) || DepthsCm.Num() != WorldPoints.Num()) return false;
    USplineComponent* Spline = Water->GetWaterSpline();
    UWaterBodyComponent* Component = Water->GetWaterBodyComponent();
    if (!Spline || !Component) return false;
    Water->Modify();
    Spline->Modify();
    Component->Modify();
    Spline->ClearSplinePoints(false);
    for (const FVector& Point : WorldPoints)
        Spline->AddSplinePoint(Point, ESplineCoordinateSpace::World, false);
    Spline->SetClosedLoop(bLake, false);
    for (int32 I = 0; I < WorldPoints.Num(); ++I)
        Spline->SetSplinePointType(I, ESplinePointType::CurveClamped, false);
    Spline->UpdateSpline();

    UWaterSplineMetadata* Data = Cast<UWaterSplineMetadata>(Spline->GetSplinePointsMetadata());
    if (!Data) return false;
    Data->Modify();
    Data->Fixup(WorldPoints.Num(),Spline);
    if (Data->Depth.Points.Num() != WorldPoints.Num() ||
        Data->WaterVelocityScalar.Points.Num() != WorldPoints.Num() || Data->RiverWidth.Points.Num() != WorldPoints.Num()) return false;
    for (int32 I = 0; I < WorldPoints.Num(); ++I)
    {
        Data->Depth.Points[I].OutVal = DepthsCm[I];
        if (!bLake) Data->RiverWidth.Points[I].OutVal = HalfWidthCm;
        Spline->SetScaleAtSplinePoint(I, FVector(Data->RiverWidth.Points[I].OutVal, DepthsCm[I], 1.), false);
        const FVector Delta = WorldPoints[FMath::Min(I+1, WorldPoints.Num()-1)] - WorldPoints[FMath::Max(0,I-1)];
        const double Grade = -Delta.Z / FMath::Max(1.,Delta.Size2D());
        Data->WaterVelocityScalar.Points[I].OutVal = bLake ? 0.f : FMath::Clamp(Grade*1600., -100., 100.);
    }
    Spline->UpdateSpline();
    FPropertyChangedEvent Edited(nullptr);
    FOnWaterBodyChangedParams Change(Edited);
    Change.bShapeOrPositionChanged = true;
    Component->OnWaterBodyChanged(Change);
    Water->MarkPackageDirty();
    return true;
}
