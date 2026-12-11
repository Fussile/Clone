#include "SurvivalAccessModule.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ASurvivalAccessModule::ASurvivalAccessModule()
{
    PrimaryActorTick.bCanEverTick = false;
    Pieces = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Structure"));
    SetRootComponent(Pieces);
    Pieces->SetMobility(EComponentMobility::Static);
    Pieces->SetCollisionProfileName(TEXT("BlockAll"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Pieces->SetStaticMesh(Cube.Object);
    Platform=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Passenger platform"));
    Gates=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Landing gates"));
    Platform->SetupAttachment(Pieces);
    Gates->SetupAttachment(Pieces);
    Cabin=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Passenger cabin"));
    Cabin->SetMobility(EComponentMobility::Movable);
    Cabin->SetupAttachment(Pieces);
    Cabin->SetStaticMesh(Cube.Object);
    Cabin->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Platform->SetMobility(EComponentMobility::Movable);
    Gates->SetMobility(EComponentMobility::Movable);
    Platform->SetStaticMesh(Cube.Object);
    Gates->SetStaticMesh(Cube.Object);
    Platform->SetRelativeScale3D(FVector(2.39,2.39,.12));
    Gates->SetCollisionProfileName(TEXT("BlockAll"));
    Platform->SetCollisionProfileName(TEXT("BlockAllDynamic"));
}

void ASurvivalAccessModule::ConfigureAccess(ESurvivalAccessType Type, int32 Floors, float FloorHeightCm,
    UMaterialInterface* Finish)
{
    AccessType = Type;
    Storeys = Floors;
    StoreyHeight = FloorHeightCm;
    Pieces->SetMaterial(0, Finish);
    OnConstruction(GetActorTransform());
}

void ASurvivalAccessModule::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Pieces->ClearInstances();
    Gates->ClearInstances();
    BuildCabin();
    Platform->SetVisibility(IsLift());
    Platform->SetCollisionEnabled(IsLift() ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    Platform->SetRelativeLocation(FVector(0,0,-6));
    Platform->SetMaterial(0,Pieces->GetMaterial(0));
    Gates->SetMaterial(0,Pieces->GetMaterial(0));
    TArray<FTransform> Parts;
    auto Block = [&](double X, double Y, double Z, double W, double D, double H)
    {
        Parts.Emplace(FQuat::Identity, FVector(X,Y,Z), FVector(W,D,H)/100.);
    };
    const int32 Count = FMath::Clamp(Storeys,1,80);
    const double Rise = FMath::Clamp(StoreyHeight,260.f,600.f);
    const int32 Steps = FMath::CeilToInt(Rise/36.);
    const double HalfRun = Steps*15.;
    for (int32 Level=0; Level<Count; ++Level)
    {
        const double Z = Level*Rise;
        if (AccessType == ESurvivalAccessType::ElevatorShaft)
        {
            Gates->AddInstance(FTransform(FQuat::Identity,FVector(0,128,Z+108),FVector(1.20,.08,2.16)));
            // Clear shaft 240 x 240 cm with a 120 x 220 cm landing opening on +Y.
            for (double Side : {-1.,1.})
            {
                Block(Side*128,0,Z+Rise/2,16,272,Rise);
                Block(Side*90,128,Z+Rise/2,60,16,Rise);
            }
            Block(0,-128,Z+Rise/2,240,16,Rise);
            Block(0,128,Z+(Rise+220)/2,120,16,Rise-220);
            continue;
        }
        for (int32 Flight=0; Flight<2; ++Flight)
        {
            const double Direction = Flight ? -1. : 1.;
            const double Y = Direction*72.;
            const double Bottom = Z + Flight*Rise/2.;
            const double LandingX = -Direction*(HalfRun+70.);
            Block(LandingX,0,Bottom-6,140,288,12);
            if (AccessType == ESurvivalAccessType::FireEscape)
            {
                for (double Edge : {-136.,136.})
                    Block(LandingX-Direction*64,Edge,Z+Rise/2.,8,8,Rise);
            }
            Block(LandingX,-142,Bottom+98,140,4,5);
            Block(LandingX,-142,Bottom+48,5,5,96);
            for (int32 Step=0; Step<Steps; ++Step)
            {
                const double X = Direction*(-HalfRun+(Step+.5)*30.);
                const double Top = Bottom + (Step+1)*Rise/(2*Steps);
                Block(X,Y,Top-5,30.5,138,10);
                if (Step%3==0)
                    Block(X,Y+Direction*66,Top+48,4,4,96);
            }
            const FVector RailStart(-Direction*HalfRun, Y+Direction*66, Bottom+100);
            const FVector RailEnd(Direction*HalfRun, Y+Direction*66, Bottom+Rise/2+100);
            const FVector Rail = RailEnd-RailStart;
            Parts.Emplace(Rail.Rotation().Quaternion(), (RailEnd+RailStart)*.5, FVector(Rail.Size(),5,5)/100.);
        }
    }
    if (AccessType != ESurvivalAccessType::ElevatorShaft)
    {
        // An exterior landing extends across the gap to the roof edge.
        const bool bOutside = AccessType == ESurvivalAccessType::FireEscape;
        Block(-HalfRun-70,bOutside ? 25 : 0,Count*Rise-6,140,bOutside ? 338 : 288,12);
    }
    Pieces->AddInstances(Parts,false,false,false);
}

void ASurvivalAccessModule::BeginPlay()
{
    Super::BeginPlay();
    if (IsLift())
    {
        BuildCabin();
        // Older baked maps have the ground-floor gate parked open.
        for (int32 Floor=0; Floor<Gates->GetInstanceCount(); ++Floor)
        {
            FTransform Gate;
            Gates->GetInstanceTransform(Floor,Gate);
            Gate.SetLocation(FVector(0,128,Floor*StoreyHeight+108));
            Gates->UpdateInstanceTransform(Floor,Gate,false,Floor+1==Gates->GetInstanceCount(),true);
        }
    }
}

void ASurvivalAccessModule::BuildCabin()
{
    Cabin->ClearInstances();
    if (!IsLift()) return;
    Cabin->SetMaterial(0,Pieces->GetMaterial(0));
    TArray<FTransform> Interior;
    auto Panel=[&](FVector Center,FVector Dimensions)
    {
        Interior.Emplace(FQuat::Identity,Center,Dimensions/100.);
    };
    // The unpowered car is parked behind closed landing doors.
    for (double Side : {-1.,1.})
    {
        Panel(FVector(Side*116,0,116),FVector(4,228,232));
        Panel(FVector(Side*108,0,92),FVector(4,170,4));
        Panel(FVector(Side*42,-108,125),FVector(16,5,21));
    }
    Panel(FVector(0,-116,116),FVector(228,4,232));
    Panel(FVector(0,0,234),FVector(234,234,4));
    Cabin->AddInstances(Interior,false,false,false);
}
