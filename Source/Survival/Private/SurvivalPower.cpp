#include "SurvivalPower.h"
#include "SurvivalWorldState.h"
#include "SurvivalFuel.h"
#include "Components/PointLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ASurvivalPower::ASurvivalPower()
{
    bReplicates=true; SetReplicateMovement(true);
    PrimaryActorTick.bCanEverTick=true; PrimaryActorTick.TickInterval=.25f;
    HitBox=CreateDefaultSubobject<UBoxComponent>(TEXT("Housing")); SetRootComponent(HitBox);
    HitBox->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Model=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Equipment"));
    Wire=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cable"));
    for (auto* Piece : {Model.Get(),Wire.Get()})
    {
        Piece->SetupAttachment(HitBox); Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    Shade=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lamp shade"));
    Shade->SetupAttachment(HitBox);
    Shade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shade->SetVisibility(false);
    Bulb=CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp light"));
    Bulb->SetupAttachment(HitBox);
    Bulb->SetRelativeLocation(FVector(0,0,40));
    Bulb->SetIntensity(1600.f);
    Bulb->SetAttenuationRadius(850.f);
    Bulb->SetLightColor(FLinearColor(1.f,.84f,.63f));
    Bulb->SetCastShadows(false);
    Bulb->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    Shade->SetStaticMesh(Tube.Object);
    Wire->SetStaticMesh(Tube.Object); Wire->SetVisibility(false);
}
ASurvivalPower* ASurvivalPower::Place(UWorld& World, const FVector& Base, const FRotator& Facing,
    EPowerUnit TypeId, int32 BatteryQuality, float Energy, APlayerState* Placer)
{
    FActorSpawnParameters Params;
    Params.OverrideLevel = World.PersistentLevel;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Device = World.SpawnActor<ASurvivalPower>(Base + FVector(0,0,150), Facing, Params);
    if (!Device) return nullptr;
    Device->Initialize(TypeId,BatteryQuality,Energy,Placer);
    const FVector Extent = Device->HitBox->GetScaledBoxExtent();
    const FVector Center = Base + FVector(0,0,Extent.Z+2.);
    if (World.OverlapBlockingTestByChannel(Center,Facing.Quaternion(),ECC_Visibility,FCollisionShape::MakeBox(Extent),
        FCollisionQueryParams(SCENE_QUERY_STAT(PlaceWiredKit),false,Device)))
    {
        Device->Destroy();
        return nullptr;
    }
    Device->SetActorLocation(Center);
    return Device;
}

void ASurvivalPower::Initialize(EPowerUnit TypeId,int32 Q,float Energy,APlayerState* Placer)
{
    Kind=static_cast<uint8>(TypeId); Quality=Q; Charge=FMath::Clamp(Energy,0.f,ScooterPower::Capacity(Q));
    InstalledBy=Placer; RefreshModel(); ForceNetUpdate();
}
void ASurvivalPower::BeginPlay() { Super::BeginPlay(); RefreshModel(); }
void ASurvivalPower::RefreshModel()
{
    if (Type()==EPowerUnit::Lamp)
    {
        Model->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
        Model->SetRelativeScale3D(FVector(.055,.055,.85));
        Shade->SetVisibility(true);
        Shade->SetRelativeLocation(FVector(0,0,34));
        Shade->SetRelativeScale3D(FVector(.35,.35,.14));
        Model->SetRelativeLocation(FVector::ZeroVector);
        HitBox->SetBoxExtent(FVector(17.5,17.5,42.5));
        return;
    }
    HitBox->SetBoxExtent(ConfigureModel(Type(),*Model));
}

FVector ASurvivalPower::ConfigureModel(EPowerUnit Type,UStaticMeshComponent& Mesh)
{
    const TCHAR* Name=Type==EPowerUnit::Solar ? TEXT("solar_panel") : Type==EPowerUnit::Generator ? TEXT("generator_lp") : TEXT("car_battery");
    const FString Path=FString::Printf(TEXT("/Game/Art/Crossroads/Vehicles/%s/%s.%s"),Name,Name,Name);
    UStaticMesh* Asset=LoadObject<UStaticMesh>(nullptr,*Path);
    if (!Asset)
    {
        Asset = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        if (!Asset) return FVector::ZeroVector;
        const FVector Extent = Type==EPowerUnit::Battery ? FVector(17,10,12) :
            Type==EPowerUnit::Solar ? FVector(70,44,5) : FVector(38,23,29);
        Mesh.SetStaticMesh(Asset);
        Mesh.SetRelativeScale3D(Extent/50.);
        Mesh.SetRelativeLocation(FVector::ZeroVector);
        return Extent;
    }
    Mesh.SetStaticMesh(Asset);
    const auto Bounds=Asset->GetBounds();
    const double Width=Type==EPowerUnit::Solar ? 140 : Type==EPowerUnit::Generator ? 76 : 34;
    const double Scale=Width/FMath::Max(1.,2*Bounds.BoxExtent.GetMax());
    Mesh.SetRelativeScale3D(FVector(Scale)); Mesh.SetRelativeLocation(-Bounds.Origin*Scale);
    return Bounds.BoxExtent*Scale;
}
FString ASurvivalPower::Label() const
{
    if (Type()==EPowerUnit::Battery)
        return FString::Printf(TEXT("Battery Q%d   %.0f / %.0f"),Quality,Charge,ScooterPower::Capacity(Quality));
    if (Type()==EPowerUnit::Lamp) return bLit ? TEXT("Work lamp (on)") : TEXT("Work lamp (unpowered)");
    if (Type()==EPowerUnit::Solar) return TEXT("Solar panel");
    return FString::Printf(TEXT("Generator   Fuel %.0f/300   Engine %.0f%%"), FuelSeconds, EngineCondition);
}
bool ASurvivalPower::Connect(ASurvivalPower* Battery)
{
    if (Type()==EPowerUnit::Battery || !IsValid(Battery) || Battery->Type()!=EPowerUnit::Battery ||
        FVector::DistSquared(GetActorLocation(),Battery->GetActorLocation())>FMath::Square(1200.)) return false;
    Load=Load==Battery ? nullptr : Battery; ForceNetUpdate(); return true;
}
void ASurvivalPower::UnpackGenerator(const FStoredGenerator& State)
{
    FuelSeconds=FMath::Clamp(State.Fuel,0.f,300.f);
    RawFuel=FMath::Clamp(State.Raw,0.f,FuelSeconds);
    EngineCondition=FMath::Clamp(State.Condition,0.f,100.f);
    ForceNetUpdate();
}

bool ASurvivalPower::Service()
{
    if (Type()!=EPowerUnit::Generator || EngineCondition>=100.f) return false;
    EngineCondition=FMath::Min(100.f,EngineCondition+40.f);
    ForceNetUpdate();
    return true;
}

bool ASurvivalPower::Refuel(bool Raw)
{
    if (Type()!=EPowerUnit::Generator || FuelSeconds>240.f) return false;
    FuelSeconds+=60.f;
    if (Raw) RawFuel+=60.f;
    ForceNetUpdate(); return true;
}
void ASurvivalPower::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if (Type()==EPowerUnit::Lamp)
    {
        if (HasAuthority())
        {
            bLit=IsValid(Load) && Load->Charge >= Seconds*.08f;
            if (bLit) Load->Charge-=Seconds*.08f;
        }
        Bulb->SetVisibility(bLit);
    }
    Wire->SetVisibility(IsValid(Load));
    if (!IsValid(Load)) return;
    const FVector A=GetActorLocation(), B=Load->GetActorLocation();
    Wire->SetWorldLocationAndRotation((A+B)*.5,FRotationMatrix::MakeFromZ(B-A).Rotator());
    Wire->SetWorldScale3D(FVector(.014,.014,(B-A).Size()*.01));
    if (!HasAuthority() || Type()==EPowerUnit::Lamp) return;
    const float Room=ScooterPower::Capacity(Load->Quality)-Load->Charge;
    if (Room<=0) return;
    float Added=0;
    if (Type()==EPowerUnit::Solar)
    {
        const auto* State = GetWorld()->GetGameState<ASurvivalWorldState>();
        const float Sun = State ? static_cast<float>(State->SolarExposure(GetActorLocation())) : 0.f;
        Added = ScooterPower::SolarGain(Sun, Seconds, Room);
    }
    else if (Type()==EPowerUnit::Generator)
    {
        if (EngineCondition<=0.f) return;
        const auto Burn=SurvivalFuel::Consume(FuelSeconds, RawFuel, FMath::Min(Seconds, Room/1.5f));
        Added=Burn.Work*1.5f;
        EngineCondition=FMath::Max(0.f,EngineCondition-Burn.Wear*.025f);
    }
    Load->Charge+=FMath::Min(Room,Added);
}
void ASurvivalPower::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ASurvivalPower,bLit);
    DOREPLIFETIME(ASurvivalPower,EngineCondition);
    DOREPLIFETIME(ASurvivalPower,Kind); DOREPLIFETIME(ASurvivalPower,Quality);
    DOREPLIFETIME(ASurvivalPower,Charge); DOREPLIFETIME(ASurvivalPower,Load);
    DOREPLIFETIME(ASurvivalPower,FuelSeconds); DOREPLIFETIME(ASurvivalPower,InstalledBy);
}
