#include "SurvivalBicycle.h"
#include "SurvivalCharacter.h"
#include "SurvivalPower.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ASurvivalBicycle::ASurvivalBicycle() : ASurvivalBicycle(false) {}
ASurvivalElectricScooter::ASurvivalElectricScooter() : ASurvivalBicycle(true) {}
ASurvivalBicycle::ASurvivalBicycle(bool bScooter) : bElectric(bScooter)
{
    bReplicates = true;
    SetReplicateMovement(true);
    auto* Body = CreateDefaultSubobject<UBoxComponent>(TEXT("Bicycle"));
    SetRootComponent(Body);
    Body->SetBoxExtent(FVector(88,22,52));
    Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Body->SetCollisionResponseToAllChannels(ECR_Ignore);
    Body->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    Parts.Init(250, PartCount);
    Spares.Init(900, PartCount);
    PrimaryActorTick.bCanEverTick = true;
    Cargo.Init(0, static_cast<int32>(ESurvivalItem::Count));
    Cargo[static_cast<int32>(bElectric ? ESurvivalItem::ScooterBasket : ESurvivalItem::PannierRack)] = 1;
    Cargo[static_cast<int32>(bElectric ? ESurvivalItem::RegenBrake : ESurvivalItem::TouringGears)] = 1;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube.Cube"));
    DistanceProxy=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VehicleHLOD"));
    DistanceProxy->SetupAttachment(Body); DistanceProxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (bElectric)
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
            Rod(Crank+FVector(0,-6,0),Crank+FVector(0,-6,13),1.4);
            Rod(Crank+FVector(0,6,0),Crank+FVector(0,6,-13),1.4);
            Rod(Crank+FVector(0,6,-13),Crank+FVector(0,16,-13),2);
            Rod(Crank+FVector(0,-6,13),Crank+FVector(0,-16,13),2);
            Rod(Rear+FVector(0,4,2),Crank+FVector(0,4,6),.75);
        }
    }
}
void ASurvivalBicycle::BeginPlay()
{
    Super::BeginPlay();
    Parts.SetNum(PartCount); Spares.SetNum(PartCount);
    for (int32& Q : Parts) Q=FMath::Clamp(Q,0,999);
    for (int32& Q : Spares) Q=FMath::Clamp(Q,0,999);
    auto LoadVehicleMesh=[](const TCHAR* Name)
    {
        return LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Art/Crossroads/Vehicles/%s/%s.%s"),Name,Name,Name));
    };
    DistanceProxy->SetStaticMesh(LoadVehicleMesh(bElectric ? TEXT("ScooterHLOD") : TEXT("BicycleHLOD")));
    DistanceProxy->MinDrawDistance=4500.f;
    if (bElectric)
    {
        Basket->SetStaticMesh(LoadVehicleMesh(TEXT("ScooterBasket")));
        const TCHAR* Assets[]={TEXT("ScooterFrame"),TEXT("ScooterWheel"),TEXT("ScooterWheel"),TEXT("ScooterBars"),TEXT("ScooterBattery")};
        for (int32 I=0; I<ScooterParts.Num(); ++I) ScooterParts[I]->SetStaticMesh(LoadVehicleMesh(Assets[I]));
    }
    RefreshParts();
}
void ASurvivalBicycle::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Rider) { LastSpeed=0.f; return; }
    const double Speed = FVector::DotProduct(Rider->GetVelocity(),GetActorForwardVector());
    if (bElectric)
    {
        const float Current=FMath::Abs(float(Speed));
        if (HasAuthority())
        {
            const float Spent=FMath::Min(Charge,ScooterPower::TravelCost(Current*.01f*DeltaSeconds,Parts[3]));
            if (!bBraking) RegenReserve=FMath::Min(RegenReserve+.4f*Spent,1.f);
            const float Recovered=bBraking && (Mods&2) ? FMath::Min(RegenReserve,ScooterPower::Recovered(LastSpeed,Current)) : 0.f;
            RegenReserve-=Recovered;
            Charge=FMath::Clamp(Charge-Spent+Recovered,0.f,ScooterPower::Capacity(Parts[3]));
        }
        LastSpeed=Current;
        WheelAngle=FMath::Fmod(WheelAngle+float(FMath::RadiansToDegrees(Speed*DeltaSeconds/9.)),360.f);
        for (int32 I : {1,2}) ScooterParts[I]->SetRelativeRotation(FRotator(-WheelAngle,0,0));
        return;
    }
    WheelAngle = FMath::Fmod(WheelAngle + static_cast<float>(FMath::RadiansToDegrees(Speed * DeltaSeconds / 31.)), 360.f);
    for (UInstancedStaticMeshComponent* Wheel : Wheels) Wheel->SetRelativeRotation(FRotator(-WheelAngle,0,0));
}
void ASurvivalBicycle::RefreshParts()
{
    const bool bProxy=DistanceProxy->GetStaticMesh() && Quality()>0;
    DistanceProxy->SetVisibility(bProxy);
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
    static const TCHAR* Names[]={TEXT("Frame"),TEXT("Front wheel"),TEXT("Rear wheel"),TEXT("Drivetrain")};
    static const TCHAR* ElectricNames[]={TEXT("Scooter frame"),TEXT("Scooter wheels"),TEXT("Handlebars"),TEXT("Battery")};
    return bElectric ? ElectricNames[Slot] : Names[Slot];
}
const TCHAR* ASurvivalBicycle::ModName(int32 Slot) const { if (bElectric) return Slot==0 ? TEXT("Basket") : TEXT("Regenerative braking"); return Slot==0 ? TEXT("Pannier rack") : TEXT("Touring gears"); }
int32 ASurvivalBicycle::Quality() const
{
    if (Parts.Num()!=PartCount || Parts.Contains(0)) return 0;
    int32 Total=0; for (int32 Q : Parts) Total+=Q;
    return Total/PartCount;
}
int32 ASurvivalBicycle::ExpansionSlots() const { return Quality()>=850 ? 2 : Quality()>=250 ? 1 : 0; }
bool ASurvivalBicycle::CanRide() const { return !Rider && Quality()>0 && (!bElectric || Charge>0); }
bool ASurvivalBicycle::CanAccess(const ASurvivalCharacter& Player) const { return !Rider && (!LockOwner || LockOwner==Player.GetPlayerState()); }
float ASurvivalBicycle::RidingSpeed() const { if (bElectric) return bBraking || Charge<=0 ? 0.f : 780.f + Quality()*.4f; return 570.f + Quality()*.35f + ((Mods & 2) ? 130.f : 0.f); }
int32 ASurvivalBicycle::CargoLimit() const { return (Mods & 1) ? 64 : 32; }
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
bool ASurvivalBicycle::Service(int32 Slot, bool bRemove, TArray<int32>& CarriedParts)
{
    if (Slot<0 || Slot>=PartCount+ModCount) return false;
    if (Parts.IsValidIndex(Slot) && Spares.IsValidIndex(Slot))
    {
        if (!CarriedParts.IsValidIndex(Slot) || (bRemove && CarriedParts[Slot])) return false;
        int32& Replacement = bRemove || CarriedParts[Slot] ? CarriedParts[Slot] : Spares[Slot];
        if (bRemove ? !Parts[Slot] : !Replacement) return false;
        Swap(Parts[Slot],Replacement);
        if (!(bElectric && Slot==3 && bRemove) && (Mods >> ExpansionSlots()) != 0) { Swap(Parts[Slot],Replacement); return false; }
        RefreshParts();
    }
    else
    {
        const int32 Index=Slot-PartCount;
        if (Index<0 || Index>=ModCount || (Index>=ExpansionSlots() && !(Mods & (1<<Index)))) return false;
        const int32 Kit = static_cast<int32>(bElectric ? ESurvivalItem::ScooterBasket : ESurvivalItem::PannierRack) + Index;
        const bool bInstalled = (Mods & (1<<Index)) != 0;
        if (!bInstalled && Cargo[Kit] < 1) return false;
        if (bInstalled)
        {
            int32 Total=0; for (int32 Count : Cargo) Total+=Count;
            if (Total+1 > (Index==0 ? 32 : CargoLimit())) return false;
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
    AttachToActor(&Player,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    SetActorRelativeLocation(FVector(0,0,-36)); ForceNetUpdate();
}
void ASurvivalBicycle::Park()
{
    DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ParkBicycle), false, this);
    Query.AddIgnoredActor(Rider.Get());
    const FVector Here=GetActorLocation();
    if (GetWorld()->LineTraceSingleByChannel(Hit, Here+FVector::UpVector*65, Here-FVector::UpVector*200,ECC_Visibility,Query))
        SetActorLocation(Hit.ImpactPoint+FVector::UpVector*53);
    bBraking=false; LastSpeed=0; RegenReserve=0; Rider=nullptr; ForceNetUpdate();
}
void ASurvivalBicycle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ASurvivalBicycle,Rider); DOREPLIFETIME(ASurvivalBicycle,LockOwner);
    DOREPLIFETIME(ASurvivalBicycle,Revision);
    DOREPLIFETIME(ASurvivalBicycle,Charge); DOREPLIFETIME(ASurvivalBicycle,bBraking);
    DOREPLIFETIME(ASurvivalBicycle,Parts); DOREPLIFETIME(ASurvivalBicycle,Spares);
    DOREPLIFETIME(ASurvivalBicycle,Mods); DOREPLIFETIME(ASurvivalBicycle,Cargo);
}
