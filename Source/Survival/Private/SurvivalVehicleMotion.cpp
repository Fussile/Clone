#include "SurvivalBicycle.h"
#include "SurvivalCharacter.h"
#include "SurvivalPower.h"
#include "SurvivalFuel.h"
#include "SurvivalWorldState.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "LandscapeProxy.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

using FVehicleKind = VehicleDynamics::Kind;

void ASurvivalBicycle::BuildFleetMeshes()
{
    const bool bWheels=!IsAircraft();
    const FString Name = VehicleKind==FVehicleKind::Dirtbike ? TEXT("Dirtbike") : VehicleKind==FVehicleKind::Pickup ?
        TEXT("Pickup") : VehicleKind==FVehicleKind::Helicopter ? TEXT("ScrapHeli") : TEXT("Quadrotor");
    const auto Load=[&](const FString& Tag)
    {
        const FString Id=Name+Tag;
        return LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Art/Crossroads/Vehicles/%s/%s.%s"),*Id,*Id,*Id));
    };
    DistanceProxy->SetStaticMesh(Load(TEXT("HLOD")));
    const auto Add=[&](const FString& Tag,int32 Slot)
    {
        auto* Piece=NewObject<UStaticMeshComponent>(this);
        Piece->SetupAttachment(GetRootComponent());
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetCanEverAffectNavigation(false);
        Piece->ComponentTags.Add(FName(*FString::Printf(TEXT("BikePart%d"),Slot)));
        Piece->SetStaticMesh(Load(Tag));
        const bool CabGlass=(VehicleKind==FVehicleKind::Pickup && Tag==TEXT("Controls")) ||
            (VehicleKind==FVehicleKind::Helicopter && Tag==TEXT("Frame"));
        if (CabGlass && Piece->GetStaticMesh())
        {
            // The packed source meshes have a dedicated glass section. Interchange
            // can suffix slot names when assets with matching names already exist.
            int32 Pane=Piece->GetMaterialIndex(TEXT("glass"));
            if (Pane==INDEX_NONE)
                Pane=VehicleKind==FVehicleKind::Pickup ? 0 : 2;
            auto* Glass=LoadObject<UMaterialInterface>(nullptr,
                TEXT("/Game/Art/Crossroads/Vehicles/M_ClearCabGlass.M_ClearCabGlass"));
            if (Glass) Piece->SetMaterial(Pane,Glass);
        }
        Piece->RegisterComponent();
        if (Slot==1) MovingParts.Add(Piece);
    };
    Add(TEXT("Frame"),0); Add(bWheels ? TEXT("Controls") : TEXT("Skids"),2); Add(TEXT("Drive"),3);
    const int32 Count = VehicleKind==FVehicleKind::Pickup || VehicleKind==FVehicleKind::Quadrotor ? 4 : 2;
    for (int32 I=0; I<Count; ++I)
        Add(FString::Printf(TEXT("%s%d"), bWheels ? TEXT("Wheel") : TEXT("Rotor"), I),1);
}

void ASurvivalBicycle::SetDriveInput(float Throttle,float Steer,float Lift,bool Brake)
{
    if (!Rider || !HasAuthority() || !FMath::IsFinite(Throttle) || !FMath::IsFinite(Steer) || !FMath::IsFinite(Lift)) return;
    Input={FMath::Clamp(Throttle,-1.f,1.f),FMath::Clamp(Steer,-1.f,1.f),FMath::Clamp(Lift,-1.f,1.f),Brake};
    LastInputTime=GetWorld()->GetTimeSeconds();
}

void ASurvivalBicycle::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (HasAuthority() && (Rider || bSettling))
    {
        const double Now=GetWorld()->GetTimeSeconds();
        if (!Rider || Now-LastInputTime>.45) Input={};
        if (!Rider) Input.Brake=true;
        bBraking=Input.Brake;
        if (!IsAircraft() && Now>=NextSurfaceSample)
        {
            NextSurfaceSample=Now+.25;
            if (const auto* Weather=GetWorld()->GetGameState<ASurvivalWorldState>())
            {
                const FVector Here=GetActorLocation();
                const float Rain=FMath::Clamp(static_cast<float>(Weather->WeatherAt(Here).Rain),0.f,1.f);
                SurfaceGrip=Weather->SnowAt(Here)>1.f ? .44f : 1.f-.26f*Rain;
            }
        }
        const float Duration=FMath::Min(DeltaSeconds,.25f);
        const int32 Steps=FMath::Max(1,FMath::CeilToInt(Duration*60.f));
        for (int32 I=0; Duration>0 && I<Steps; ++I) DriveStep(Duration/Steps);
        if (!Rider && bOnGround && std::hypot(Motion.X,Motion.Y)<2. && FMath::Abs(Motion.Z)<2)
        {
            bSettling=false; Motion.X=Motion.Y=Motion.Z=0.; VisualSpeed=0; RotorSpeed=0; ForceNetUpdate();
        }
    }
    AnimateVehicle(DeltaSeconds);
}

void ASurvivalBicycle::DriveStep(float Seconds)
{
    const FVector Here=GetActorLocation();
    const float Clearance=VehicleKind>=FVehicleKind::Dirtbike ? 57.f : 53.f;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(VehicleContact),false,this);
    Query.bReturnPhysicalMaterial=true;
    if (Rider) Query.AddIgnoredActor(Rider.Get());
    FHitResult Ground;
    const bool HasFloor=GetWorld()->LineTraceSingleByChannel(Ground,Here+FVector::UpVector*12,
        Here-FVector::UpVector*(Clearance+22.f),ECC_Visibility,Query) && Ground.ImpactNormal.Z>.62;
    const double Gap=HasFloor ? Here.Z-Ground.ImpactPoint.Z-Clearance/(IsAircraft() ? 1. : Ground.ImpactNormal.Z) : 1000.;
    const bool Grounded=HasFloor && Gap<=(bOnGround ? 12. : 3.) && (!IsAircraft() || Motion.Z<=0.);
    const bool Powered=Rider && Quality()>0 && (IsElectric() ? BatteryQuality()>0 && Charge>0.f : Benzine>0.f);
    VehicleDynamics::Controls Controls=Input;
    if (!Rider) { Controls.Throttle=Controls.Turn=Controls.Lift=0.; Controls.Brake=true; }
    const float SpeedScale=.86f+Quality()*.00023f+((CanConvert() && (Mods&2)) ? .14f : 0.f)
        +(VehicleKind==FVehicleKind::Bicycle && Powered ? .40f : 0.f);
    // The tangential gravity component points downhill even with no pedal input.
    const FVector Slope=Grounded ? FVector::VectorPlaneProject(FVector(0,0,-980),Ground.ImpactNormal) : FVector::ZeroVector;
    float Grip=SurfaceGrip;
    if (Grounded && !IsAircraft())
    {
        if (Cast<ALandscapeProxy>(Ground.GetActor())) Grip*=.80f;
        if (const auto* Material=Ground.PhysMaterial.Get()) Grip*=FMath::Clamp(Material->Friction*1.45f,.25f,1.25f);
    }
    VehicleDynamics::Step(VehicleKind,Motion,Controls,Seconds,Grip,Grounded,Powered,IsElectric(),SpeedScale,Slope.X,Slope.Y);
    if (Grounded && !IsAircraft())
        Motion.Z=-(Motion.X*Ground.ImpactNormal.X+Motion.Y*Ground.ImpactNormal.Y)/Ground.ImpactNormal.Z;
    FVector Delta(Motion.X*Seconds,Motion.Y*Seconds,Motion.Z*Seconds);
    if (Grounded && (!IsAircraft() || Motion.Z<=0.)) Delta.Z-=FMath::Clamp(Gap,-12.,12.);
    const FVector Forward(std::cos(Motion.Heading),std::sin(Motion.Heading),0.);
    const FVector Up=Grounded && !IsAircraft() ? Ground.ImpactNormal : FVector::UpVector;
    const FQuat Desired=FRotationMatrix::MakeFromXZ(Forward,Up).ToQuat();
    const auto* Box=CastChecked<UBoxComponent>(GetRootComponent());
    const FQuat Facing=!Desired.Equals(GetActorQuat()) && GetWorld()->OverlapBlockingTestByChannel(Here,Desired,ECC_Vehicle,
        FCollisionShape::MakeBox(Box->GetScaledBoxExtent()),Query) ? GetActorQuat() : Desired;
    if (Facing.Equals(GetActorQuat()) && !Facing.Equals(Desired)) Motion.Heading=FMath::DegreesToRadians(GetActorRotation().Yaw);
    FHitResult Hit;
    SetActorLocationAndRotation(Here+Delta,Facing,true,&Hit);
    bOnGround=Grounded && (!IsAircraft() || Motion.Z<=0.);
    if (Hit.bBlockingHit)
    {
        const FVector V(Motion.X,Motion.Y,Motion.Z);
        const FVector Slide=V-FMath::Min(0.,FVector::DotProduct(V,Hit.Normal))*Hit.Normal;
        Motion.X=Slide.X; Motion.Y=Slide.Y; Motion.Z=Slide.Z;
        if (Hit.Normal.Z>.62 && Delta.Z<=0.) bOnGround=true;
    }
    VisualSpeed=static_cast<float>(Motion.X*Forward.X+Motion.Y*Forward.Y);
    VisualSteering=static_cast<float>(Motion.Steering*VehicleDynamics::Profiles[static_cast<int32>(VehicleKind)].SteerDegrees/(1.+1.5*FMath::Abs(VisualSpeed)/VehicleDynamics::Profiles[static_cast<int32>(VehicleKind)].TopSpeed));
    CrankDegrees=static_cast<float>(Motion.Crank*180./VehicleDynamics::Pi);
    RotorSpeed=IsAircraft() && (Powered || !bOnGround) ? (Powered ? 840.f : 240.f) : 0.f;
    const float Speed=FMath::Abs(VisualSpeed);
    if (Powered)
    {
        const bool FootReverse=Controls.Throttle<0. && VehicleDynamics::CanFootReverse(VehicleKind);
        const float Effort=IsAircraft() ? .48f + .36f*FMath::Abs(float(Controls.Throttle)) + .16f*FMath::Max(0.f,float(Controls.Lift)) :
            Controls.Brake || FootReverse ? 0.f : FMath::Abs(float(Controls.Throttle));
        if (IsElectric())
        {
            const float Cost=Effort*Seconds*ScooterPower::TravelCost(FMath::Max(IsAircraft()?9.f:2.f, Speed*.01f),BatteryQuality());
            Charge=FMath::Max(0.f,Charge-Cost);
            RegenReserve=FMath::Min(1.f,RegenReserve+.4f*Cost);
        }
        else
        {
            const auto Burn=SurvivalFuel::Consume(Benzine,RawInTank,Seconds*(.009f+Effort*(IsAircraft() ? .21f : .12f)));
            EngineWear+=Burn.Wear*.25f;
            const int32 Lost=FMath::FloorToInt(EngineWear);
            if (Lost>0)
            {
                EngineWear-=Lost;
                Parts[3]=FMath::Max(0,Parts[3]-Lost);
                ++Revision;
                if (!Parts[3]) RefreshParts();
                ForceNetUpdate();
            }
        }
    }
    if (VehicleKind==FVehicleKind::Scooter && (Mods&2) && Controls.Brake && Grounded)
    {
        const float Gain=FMath::Min(RegenReserve,ScooterPower::Recovered(LastSpeed,Speed));
        Charge=FMath::Min(ScooterPower::Capacity(BatteryQuality()),Charge+Gain); RegenReserve-=Gain;
    }
    LastSpeed=Speed;
}

void ASurvivalBicycle::AnimateVehicle(float Seconds)
{
    if (FMath::Abs(VisualSpeed)<.1f && RotorSpeed==0.f && !Rider) return;
    const float Radius=VehicleKind==FVehicleKind::Scooter ? 9.f : VehicleKind==FVehicleKind::Pickup ? 36.f : 31.f;
    WheelAngle=FMath::Fmod(WheelAngle+(IsAircraft() ? RotorSpeed : FMath::RadiansToDegrees(VisualSpeed/Radius))*Seconds,360.f);
    for (int32 I=0; I<Wheels.Num(); ++I) Wheels[I]->SetRelativeRotation(FRotator(-WheelAngle,I==0 ? VisualSteering : 0.f,0));
    if (Cranks) Cranks->SetRelativeRotation(FRotator(-CrankDegrees,0,0));
    if (VehicleKind==FVehicleKind::Scooter)
        for (int32 I : {1,2}) ScooterParts[I]->SetRelativeRotation(FRotator(-WheelAngle,I==2 ? VisualSteering : 0.f,0));
    for (int32 I=0; I<MovingParts.Num(); ++I)
    {
        auto* Mesh=MovingParts[I].Get();
        if (!Mesh->GetStaticMesh()) continue;
        FVector Pivot=Mesh->GetStaticMesh()->GetBounds().Origin;
        const bool Tail=VehicleKind==FVehicleKind::Helicopter && I==1;
        if (VehicleKind==FVehicleKind::Helicopter)
            Pivot=Tail ? FVector(-521.04,0,105.24) : FVector(-9.36,0,175.44);
        const bool Front=!IsAircraft() && I<(VehicleKind==FVehicleKind::Pickup ? 2 : 1);
        const FQuat Turn=IsAircraft() && !Tail ? FQuat(FVector::UpVector,FMath::DegreesToRadians(WheelAngle)*(I%2 ? -1 : 1)) :
            FRotator(-WheelAngle,Front ? VisualSteering : 0.f,0).Quaternion();
        Mesh->SetRelativeTransform(FTransform(Turn,Pivot-Turn.RotateVector(Pivot)));
    }
}
