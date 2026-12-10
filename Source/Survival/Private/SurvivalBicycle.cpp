#include "SurvivalBicycle.h"
#include "SurvivalCharacter.h"
#include "SurvivalWorldState.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "SurvivalPower.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

using EVehicleKind = VehicleDynamics::Kind;

ASurvivalBicycle::ASurvivalBicycle() : ASurvivalBicycle(EVehicleKind::Bicycle) {}
ASurvivalElectricScooter::ASurvivalElectricScooter() : ASurvivalBicycle(EVehicleKind::Scooter) {}
ASurvivalDirtbike::ASurvivalDirtbike() : ASurvivalBicycle(EVehicleKind::Dirtbike) {}
ASurvivalPickup::ASurvivalPickup() : ASurvivalBicycle(EVehicleKind::Pickup) {}
ASurvivalScrapHelicopter::ASurvivalScrapHelicopter() : ASurvivalBicycle(EVehicleKind::Helicopter) {}
ASurvivalQuadrotor::ASurvivalQuadrotor() : ASurvivalBicycle(EVehicleKind::Quadrotor) {}
ASurvivalBicycle::ASurvivalBicycle(EVehicleKind InKind) : VehicleKind(InKind)
{
    bReplicates = true;
    SetReplicateMovement(true);
    auto* Body = CreateDefaultSubobject<UBoxComponent>(TEXT("Bicycle"));
    SetRootComponent(Body);
    const FVector Extents[] = {{82,22,45},{52,20,44},{100,36,48},{231,97,50},{199,75,48},{131,130,48}};
    Body->SetBoxExtent(Extents[static_cast<int32>(InKind)]);
    Body->SetCollisionObjectType(ECC_Vehicle);
    Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Body->SetCollisionResponseToAllChannels(ECR_Ignore);
    Body->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    for (const ECollisionChannel Channel : {ECC_WorldStatic,ECC_WorldDynamic,ECC_Vehicle,ECC_Pawn})
        Body->SetCollisionResponseToChannel(Channel,ECR_Block);
    Parts.Init(250, PartCount);
    Spares.Init(900, PartCount);
    PrimaryActorTick.bCanEverTick = true;
    Cargo.Init(0, static_cast<int32>(ESurvivalItem::Count));
    for (int32 I=0; I<ModCount(); ++I) Cargo[static_cast<int32>(ModItem(I))]=1;
    if (InKind==EVehicleKind::Dirtbike || InKind==EVehicleKind::Pickup || InKind==EVehicleKind::Helicopter)
    {
        Benzine=60.f;
        Cargo[static_cast<int32>(ESurvivalItem::Benzine)]=5;
    }
    if (CanConvert()) ConversionBattery=250;
    Charge=ScooterPower::Capacity(BatteryQuality())*.60f;
    SpareCharge=ScooterPower::Capacity(900)*.30f;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube.Cube"));
    DistanceProxy=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VehicleHLOD"));
    DistanceProxy->SetupAttachment(Body); DistanceProxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (VehicleKind == EVehicleKind::Scooter)
    {
        Basket=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CargoBasket"));
        Basket->SetupAttachment(Body); Basket->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Cargo[static_cast<int32>(ESurvivalItem::FuelCell)]=2;
        Charge=ScooterPower::Capacity(Parts[3])*.6f;
        SpareCharge=ScooterPower::Capacity(Spares[3])*.3f;
        const TCHAR* Names[]={TEXT("ScooterFrame"),TEXT("RearTyre"),TEXT("FrontTyre"),TEXT("ScooterBars"),TEXT("ScooterBattery")};
        const int32 Slots[]={0,1,1,2,3};
        for (int32 I=0; I<5; ++I)
        {
            auto* Piece=CreateDefaultSubobject<UStaticMeshComponent>(FName(Names[I]));
            Piece->SetupAttachment(Body); Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Piece->ComponentTags.Add(FName(*FString::Printf(TEXT("BikePart%d"),Slots[I])));
            if (I==1 || I==2) Piece->SetRelativeLocation(FVector(I==1 ? -45 : 45,0,-42));
            ScooterParts.Add(Piece);
        }
        return;
    }
    if (CanConvert())
    {
        MotorKit=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ConversionDrive"));
        MotorKit->SetupAttachment(Body); MotorKit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        MotorKit->SetRelativeLocation(VehicleKind==EVehicleKind::Bicycle ? FVector(0,0,-8) : FVector(0,8,-8));
    }
    if (InKind!=EVehicleKind::Bicycle) return;
    for (int32 Slot = 0; Slot < PartCount; ++Slot)
    {
        const FName Tag(*FString::Printf(TEXT("BikePart%d"), Slot));
        auto* Tubes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Tag);
        Tubes->SetupAttachment(Body);
        Tubes->ComponentTags.Add(Tag);
        Tubes->SetStaticMesh(Tube.Object);
        Tubes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        auto Rod = [Tubes](FVector A, FVector B, double Radius)
        {
            Tubes->AddInstance(FTransform(FRotationMatrix::MakeFromZ(B-A).ToQuat(), (A+B)*.5,
                FVector(Radius*.02,Radius*.02,(B-A).Size()*.01)));
        };
        const FVector Rear(-54,0,-20), Front(54,0,-20), Crank(-4,0,-27), Seat(-20,0,36), Head(36,0,30);
        if (Slot == 1 || Slot == 2)
        {
            Wheels.Add(Tubes);
            Tubes->SetRelativeLocation(Slot == 1 ? Front : Rear);
            const FVector Hub = FVector::ZeroVector;
            for (int32 I=0; I<32; ++I)
            {
                auto Rim = [Hub](int32 N) { const double Angle=N*PI/16.; return Hub+FVector(31*FMath::Cos(Angle),0,31*FMath::Sin(Angle)); };
                Rod(Rim(I),Rim(I+1),2.2);
                if (I%2 == 0) Rod(Hub,Rim(I),.45);
            }
        }
        else if (Slot == 0)
        {
            Rod(Rear,Seat,1.7); Rod(Rear,Crank,1.7); Rod(Seat,Crank,2); Rod(Seat,Head,2);
            Rod(Head,Crank,2.4); Rod(Head,Front,2); Rod(Head,Head+FVector(3,0,15),1.8);
            Rod(FVector(39,-23,45),FVector(39,23,45),1.8);
            auto* Saddle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Saddle"));
            Saddle->SetupAttachment(Body); Saddle->ComponentTags.Add(Tag);
            Saddle->SetStaticMesh(Box.Object); Saddle->SetRelativeLocation(Seat+FVector(0,0,4));
            Saddle->SetRelativeScale3D(FVector(.23,.14,.05)); Saddle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        else
        {
            // Spin the pedals around the crank axle. The chain stays on the frame.
            Rod(Rear+FVector(0,4,2),Crank+FVector(0,4,6),.75);
            Cranks=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Cranks"));
            Cranks->SetupAttachment(Body); Cranks->SetRelativeLocation(Crank);
            Cranks->SetStaticMesh(Tube.Object); Cranks->ComponentTags.Add(Tag);
            Cranks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            const auto Pedal=[this](FVector A,FVector B,double Radius)
            {
                Cranks->AddInstance(FTransform(FRotationMatrix::MakeFromZ(B-A).ToQuat(),(A+B)*.5,
                    FVector(Radius*.02,Radius*.02,(B-A).Size()*.01)));
            };
            Pedal(FVector(0,-6,0),FVector(0,-6,13),1.4);
            Pedal(FVector(0,6,0),FVector(0,6,-13),1.4);
            Pedal(FVector(0,6,-13),FVector(0,16,-13),2);
            Pedal(FVector(0,-6,13),FVector(0,-16,13),2);
        }
    }
}
void ASurvivalBicycle::BeginPlay()
{
    Super::BeginPlay();
    Parts.SetNum(PartCount); Spares.SetNum(PartCount);
    Cargo.SetNum(static_cast<int32>(ESurvivalItem::Count));
    for (int32& Q : Parts) Q=FMath::Clamp(Q,0,999);
    for (int32& Q : Spares) Q=FMath::Clamp(Q,0,999);
    auto LoadVehicleMesh=[](const TCHAR* Name)
    {
        return LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Art/Crossroads/Vehicles/%s/%s.%s"),Name,Name,Name));
    };
    if (VehicleKind>=EVehicleKind::Dirtbike) BuildFleetMeshes();
    else DistanceProxy->SetStaticMesh(LoadVehicleMesh(VehicleKind==EVehicleKind::Scooter ? TEXT("ScooterHLOD") : TEXT("BicycleHLOD")));
    if (MotorKit) MotorKit->SetStaticMesh(LoadVehicleMesh(TEXT("ConversionMotor")));
    DistanceProxy->MinDrawDistance=4500.f;
    if (VehicleKind==EVehicleKind::Scooter)
    {
        Basket->SetStaticMesh(LoadVehicleMesh(TEXT("ScooterBasket")));
        const TCHAR* Assets[]={TEXT("ScooterFrame"),TEXT("ScooterWheel"),TEXT("ScooterWheel"),TEXT("ScooterBars"),TEXT("ScooterBattery")};
        for (int32 I=0; I<ScooterParts.Num(); ++I) ScooterParts[I]->SetStaticMesh(LoadVehicleMesh(Assets[I]));
    }
    RefreshParts();
}
void ASurvivalBicycle::RefreshParts()
{
    const bool bProxy=DistanceProxy->GetStaticMesh() && Quality()>0;
    DistanceProxy->SetVisibility(bProxy);
    if (MotorKit) { MotorKit->SetVisibility(IsElectric()); MotorKit->SetCullDistance(4500.f); }
    if (Basket) { Basket->SetVisibility((Mods&1)!=0); Basket->SetCullDistance(bProxy ? 4600.f : 0.f); }
    for (int32 I=0; I<Parts.Num(); ++I)
        for (auto* Component : GetComponentsByTag(UStaticMeshComponent::StaticClass(), FName(*FString::Printf(TEXT("BikePart%d"), I))))
        {
            auto* Piece=CastChecked<UStaticMeshComponent>(Component);
            Piece->SetCullDistance(bProxy ? 4600.f : 0.f);
            Piece->SetVisibility(Parts[I]>0);
        }
}
const TCHAR* ASurvivalBicycle::PartName(int32 Slot) const
{
    static const TCHAR* Names[][4]={
        {TEXT("Frame"),TEXT("Front wheel"),TEXT("Rear wheel"),TEXT("Drivetrain")},
        {TEXT("Scooter frame"),TEXT("Scooter wheels"),TEXT("Handlebars"),TEXT("Battery")},
        {TEXT("Trail frame"),TEXT("Off-road wheels"),TEXT("Fork and bars"),TEXT("Drive unit")},
        {TEXT("Truck chassis"),TEXT("Axles and wheels"),TEXT("Cab and steering"),TEXT("Powertrain")},
        {TEXT("Airframe"),TEXT("Rotor assembly"),TEXT("Landing skids"),TEXT("Engine")},
        {TEXT("Flight frame"),TEXT("Four lift motors"),TEXT("Landing skids"),TEXT("Flight battery")}
    };
    return Names[static_cast<int32>(VehicleKind)][Slot];
}
bool ASurvivalBicycle::CanConvert() const { return VehicleKind==EVehicleKind::Bicycle || VehicleKind==EVehicleKind::Dirtbike; }
bool ASurvivalBicycle::IsElectric() const
{
    return VehicleKind==EVehicleKind::Scooter || VehicleKind==EVehicleKind::Quadrotor || (CanConvert() && (Mods&4));
}
bool ASurvivalBicycle::HasBatteryBay() const { return CanConvert() || IsElectric(); }
int32 ASurvivalBicycle::BatteryQuality() const { return CanConvert() ? ConversionBattery : IsElectric() && Parts.IsValidIndex(3) ? Parts[3] : 0; }
int32 ASurvivalBicycle::ModCount() const { return CanConvert() ? 3 : VehicleKind==EVehicleKind::Scooter ? 2 : 1; }
int32 ASurvivalBicycle::ModThreshold(int32 Slot) const { return Slot==1 ? 850 : 250; }
ESurvivalItem ASurvivalBicycle::ModItem(int32 Slot) const
{
    if (Slot==2) return VehicleKind==EVehicleKind::Bicycle ? ESurvivalItem::PedalAssist : ESurvivalItem::ElectricDrive;
    if (Slot==1) return VehicleKind==EVehicleKind::Scooter ? ESurvivalItem::RegenBrake : ESurvivalItem::TouringGears;
    return VehicleKind==EVehicleKind::Scooter ? ESurvivalItem::ScooterBasket : ESurvivalItem::PannierRack;
}
const TCHAR* ASurvivalBicycle::ModName(int32 Slot) const { return SurvivalItemName(ModItem(Slot)); }
const TCHAR* ASurvivalBicycle::VehicleName() const
{
    static const TCHAR* Names[]={TEXT("Bicycle"),TEXT("Electric scooter"),TEXT("Dirtbike"),TEXT("Pickup truck"),TEXT("Scrap helicopter"),TEXT("Electric quadrotor")};
    if (CanConvert() && IsElectric()) return VehicleKind==EVehicleKind::Bicycle ? TEXT("E-bike") : TEXT("Electric dirtbike");
    return Names[static_cast<int32>(VehicleKind)];
}
int32 ASurvivalBicycle::Quality() const
{
    if (Parts.Num()!=PartCount || Parts.Contains(0)) return 0;
    int32 Total=0; for (int32 Q : Parts) Total+=Q;
    return Total/PartCount;
}
int32 ASurvivalBicycle::ExpansionSlots() const
{
    int32 Count=0;
    for (int32 Slot=0; Slot<ModCount(); ++Slot) if (Quality()>=ModThreshold(Slot)) ++Count;
    return Count;
}
bool ASurvivalBicycle::CanRide() const { return !Rider && Quality()>0; }
bool ASurvivalBicycle::CanAccess(const ASurvivalCharacter& Player) const { return !Rider && (!LockOwner || LockOwner==Player.GetPlayerState()); }
int32 ASurvivalBicycle::CargoLimit() const { return (VehicleKind==EVehicleKind::Pickup ? 128 : 32)*((Mods&1) ? 2 : 1); }
float ASurvivalBicycle::SeatHeight() const { return VehicleKind==EVehicleKind::Pickup ? 9.f : IsAircraft() ? 19.f : 36.f; }
float ASurvivalBicycle::ExitDistance() const { return CastChecked<UBoxComponent>(GetRootComponent())->GetScaledBoxExtent().Y+60.f; }
bool ASurvivalBicycle::CanPark() const { return bOnGround && std::hypot(Motion.X,Motion.Y)<160.; }
bool ASurvivalBicycle::RefuelFromCargo(ESurvivalItem Grade)
{
    if (Grade!=ESurvivalItem::RawBenzine && Grade!=ESurvivalItem::Benzine) return false;
    const int32 Index=static_cast<int32>(Grade);
    if (IsElectric() || VehicleKind==EVehicleKind::Bicycle || Benzine>=100.f || Cargo[Index]<=0) return false;
    const float Added=FMath::Min(20.f,100.f-Benzine);
    --Cargo[Index];
    Benzine+=Added;
    if (Grade==ESurvivalItem::RawBenzine) RawInTank+=Added;
    ++Revision;
    ForceNetUpdate();
    return true;
}
bool ASurvivalBicycle::ExchangeBattery(int32& HeldQuality,float& HeldCharge,bool Remove)
{
    if (!CanConvert() || (Remove ? !ConversionBattery || HeldQuality!=0 : HeldQuality<=0)) return false;
    Swap(ConversionBattery,HeldQuality); Swap(Charge,HeldCharge); ++Revision; ForceNetUpdate(); return true;
}
bool ASurvivalBicycle::AcceptsCargo(ESurvivalItem Item)
{
    return IsWorkshopItem(Item) || (Item>=ESurvivalItem::Food && Item<=ESurvivalItem::TimberDoor)
        || (Item>=ESurvivalItem::RifleRounds && Item<=ESurvivalItem::FieldDressing)
        || Item==ESurvivalItem::Arrows || Item==ESurvivalItem::Bolts;
}
bool ASurvivalBicycle::TransferCargo(ESurvivalItem Item, bool bDeposit)
{
    const int32 Index=static_cast<int32>(Item);
    if (!AcceptsCargo(Item) || !Cargo.IsValidIndex(Index)) return false;
    int32 Total=0; for (int32 Count : Cargo) Total+=Count;
    if (bDeposit ? Total>=CargoLimit() : Cargo[Index]<=0) return false;
    Cargo[Index]+=bDeposit ? 1 : -1; ++Revision; ForceNetUpdate(); return true;
}
bool ASurvivalBicycle::Service(int32 Slot, bool bRemove, TArray<int32>& CarriedParts, int32 PouchOffset)
{
    if (Slot<0 || Slot>=PartCount+ModCount()) return false;
    if (Parts.IsValidIndex(Slot) && Spares.IsValidIndex(Slot))
    {
        if (!CarriedParts.IsValidIndex(PouchOffset+Slot) || (bRemove && CarriedParts[PouchOffset+Slot])) return false;
        int32& Replacement = bRemove || CarriedParts[PouchOffset+Slot] ? CarriedParts[PouchOffset+Slot] : Spares[Slot];
        if (bRemove ? !Parts[Slot] : !Replacement) return false;
        Swap(Parts[Slot],Replacement);
        for (int32 I=0; I<ModCount(); ++I)
            if ((Mods&(1<<I)) && Quality()<ModThreshold(I) && !(IsElectric() && !CanConvert() && Slot==3 && bRemove))
            { Swap(Parts[Slot],Replacement); return false; }
        RefreshParts();
    }
    else
    {
        const int32 Index=Slot-PartCount;
        if (Index<0 || Index>=ModCount() || (Quality()<ModThreshold(Index) && !(Mods & (1<<Index)))) return false;
        const int32 Kit = static_cast<int32>(ModItem(Index));
        const bool bInstalled = (Mods & (1<<Index)) != 0;
        if (!bInstalled && Cargo[Kit] < 1) return false;
        if (bInstalled)
        {
            int32 Total=0; for (int32 Count : Cargo) Total+=Count;
            if (Total+1 > (Index==0 ? CargoLimit()/2 : CargoLimit())) return false;
        }
        Cargo[Kit] += bInstalled ? 1 : -1;
        Mods ^= 1<<Index;
        RefreshParts();
    }
    ++Revision; ForceNetUpdate(); return true;
}
void ASurvivalBicycle::ToggleLock(ASurvivalCharacter& Player)
{
    if (CanAccess(Player)) LockOwner=LockOwner ? nullptr : Player.GetPlayerState();
    ForceNetUpdate();
}
void ASurvivalBicycle::Mount(ASurvivalCharacter& Player)
{
    Rider=&Player;
    Motion.Heading=FMath::DegreesToRadians(GetActorRotation().Yaw);
    bSettling=false; Input={}; SetActorTickEnabled(true);
    Player.GetCharacterMovement()->StopMovementImmediately();
    Player.GetCharacterMovement()->DisableMovement();
    Player.GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Player.AttachToActor(this,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    Player.SetActorRelativeLocation(FVector(VehicleKind==EVehicleKind::Helicopter ? 79 : VehicleKind==EVehicleKind::Pickup ? 32 : 0,
        VehicleKind==EVehicleKind::Pickup || VehicleKind==EVehicleKind::Helicopter ? -28 : 0,SeatHeight()));
    ForceNetUpdate();
}
void ASurvivalBicycle::Park()
{
    if (Rider) Rider->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    Rider=nullptr; Input={}; bBraking=false; RegenReserve=0.f; bSettling=true;
    ForceNetUpdate();
}
void ASurvivalBicycle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ASurvivalBicycle,Rider); DOREPLIFETIME(ASurvivalBicycle,LockOwner);
    DOREPLIFETIME(ASurvivalBicycle,Revision);
    DOREPLIFETIME(ASurvivalBicycle,Benzine); DOREPLIFETIME(ASurvivalBicycle,ConversionBattery);
    DOREPLIFETIME(ASurvivalBicycle,VisualSteering); DOREPLIFETIME(ASurvivalBicycle,VisualSpeed); DOREPLIFETIME(ASurvivalBicycle,CrankDegrees);
    DOREPLIFETIME(ASurvivalBicycle,RotorSpeed);
    DOREPLIFETIME(ASurvivalBicycle,Charge); DOREPLIFETIME(ASurvivalBicycle,bBraking);
    DOREPLIFETIME(ASurvivalBicycle,Parts); DOREPLIFETIME(ASurvivalBicycle,Spares);
    DOREPLIFETIME(ASurvivalBicycle,Mods); DOREPLIFETIME(ASurvivalBicycle,Cargo);
}
