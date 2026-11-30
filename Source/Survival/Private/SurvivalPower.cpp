#include "SurvivalPower.h"
#include "SurvivalWorldState.h"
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
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    Wire->SetStaticMesh(Tube.Object); Wire->SetVisibility(false);
}
void ASurvivalPower::Initialize(EPowerUnit TypeId,int32 Q,float Energy,APlayerState* Placer)
{
    Kind=static_cast<uint8>(TypeId); Quality=Q; Charge=FMath::Clamp(Energy,0.f,ScooterPower::Capacity(Q));
    InstalledBy=Placer; RefreshModel(); ForceNetUpdate();
}
void ASurvivalPower::BeginPlay() { Super::BeginPlay(); RefreshModel(); }
void ASurvivalPower::RefreshModel()
{
    const TCHAR* Name=Type()==EPowerUnit::Solar ? TEXT("solar_panel") : Type()==EPowerUnit::Generator ? TEXT("generator_lp") : TEXT("car_battery");
    const FString Path=FString::Printf(TEXT("/Game/Art/Crossroads/Vehicles/%s/%s.%s"),Name,Name,Name);
    UStaticMesh* Asset=LoadObject<UStaticMesh>(nullptr,*Path);
    if (!Asset) return;
    Model->SetStaticMesh(Asset);
    const auto Bounds=Asset->GetBounds();
    const double Width=Type()==EPowerUnit::Solar ? 140 : Type()==EPowerUnit::Generator ? 76 : 34;
    const double Scale=Width/FMath::Max(1.,2*Bounds.BoxExtent.GetMax());
    HitBox->SetBoxExtent(Bounds.BoxExtent*Scale);
    Model->SetRelativeScale3D(FVector(Scale)); Model->SetRelativeLocation(-Bounds.Origin*Scale);
}
FString ASurvivalPower::Label() const
{
    if (Type()==EPowerUnit::Battery)
        return FString::Printf(TEXT("Battery Q%d   %.0f / %.0f"),Quality,Charge,ScooterPower::Capacity(Quality));
    if (Type()==EPowerUnit::Solar) return TEXT("Solar panel");
    return FString::Printf(TEXT("Generator   %.0fs fuel"),FuelSeconds);
}
bool ASurvivalPower::Connect(ASurvivalPower* Battery)
{
    if (Type()==EPowerUnit::Battery || !IsValid(Battery) || Battery->Type()!=EPowerUnit::Battery ||
        FVector::DistSquared(GetActorLocation(),Battery->GetActorLocation())>FMath::Square(1200.)) return false;
    Load=Load==Battery ? nullptr : Battery; ForceNetUpdate(); return true;
}
bool ASurvivalPower::Refuel()
{
    if (Type()!=EPowerUnit::Generator || FuelSeconds>240.f) return false;
    FuelSeconds+=60.f; ForceNetUpdate(); return true;
}
void ASurvivalPower::Tick(float Seconds)
{
    Super::Tick(Seconds);
    Wire->SetVisibility(IsValid(Load));
    if (!IsValid(Load)) return;
    const FVector A=GetActorLocation(), B=Load->GetActorLocation();
    Wire->SetWorldLocationAndRotation((A+B)*.5,FRotationMatrix::MakeFromZ(B-A).Rotator());
    Wire->SetWorldScale3D(FVector(.014,.014,(B-A).Size()*.01));
    if (!HasAuthority()) return;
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
        Added=ScooterPower::GeneratorGain(FuelSeconds,Seconds,Room);
    }
    Load->Charge+=FMath::Min(Room,Added);
}
void ASurvivalPower::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ASurvivalPower,Kind); DOREPLIFETIME(ASurvivalPower,Quality);
    DOREPLIFETIME(ASurvivalPower,Charge); DOREPLIFETIME(ASurvivalPower,Load);
    DOREPLIFETIME(ASurvivalPower,FuelSeconds); DOREPLIFETIME(ASurvivalPower,InstalledBy);
}
