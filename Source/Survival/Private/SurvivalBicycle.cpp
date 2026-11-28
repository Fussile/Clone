#include "SurvivalBicycle.h"
#include "SurvivalCharacter.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ASurvivalBicycle::ASurvivalBicycle()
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
    Cargo[static_cast<int32>(ESurvivalItem::PannierRack)] = 1;
    Cargo[static_cast<int32>(ESurvivalItem::TouringGears)] = 1;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube.Cube"));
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
    RefreshParts();
}
void ASurvivalBicycle::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Rider) return;
    const double Speed = FVector::DotProduct(Rider->GetVelocity(),GetActorForwardVector());
    WheelAngle = FMath::Fmod(WheelAngle + static_cast<float>(FMath::RadiansToDegrees(Speed * DeltaSeconds / 31.)), 360.f);
    for (UInstancedStaticMeshComponent* Wheel : Wheels) Wheel->SetRelativeRotation(FRotator(-WheelAngle,0,0));
}
void ASurvivalBicycle::RefreshParts()
{
    for (int32 I=0; I<Parts.Num(); ++I)
        for (auto* Component : GetComponentsByTag(UStaticMeshComponent::StaticClass(), FName(*FString::Printf(TEXT("BikePart%d"), I))))
            CastChecked<UStaticMeshComponent>(Component)->SetVisibility(Parts[I]>0);
}
const TCHAR* ASurvivalBicycle::PartName(int32 Slot)
{
    static const TCHAR* Names[]={TEXT("Frame"),TEXT("Front wheel"),TEXT("Rear wheel"),TEXT("Drivetrain")};
    return Names[Slot];
}
const TCHAR* ASurvivalBicycle::ModName(int32 Slot) { return Slot==0 ? TEXT("Pannier rack") : TEXT("Touring gears"); }
int32 ASurvivalBicycle::Quality() const
{
    if (Parts.Num()!=PartCount || Parts.Contains(0)) return 0;
    int32 Total=0; for (int32 Q : Parts) Total+=Q;
    return Total/PartCount;
}
int32 ASurvivalBicycle::ExpansionSlots() const { return Quality()>=850 ? 2 : Quality()>=250 ? 1 : 0; }
bool ASurvivalBicycle::CanRide() const { return !Rider && Quality()>0; }
bool ASurvivalBicycle::CanAccess(const ASurvivalCharacter& Player) const { return !Rider && (!LockOwner || LockOwner==Player.GetPlayerState()); }
float ASurvivalBicycle::RidingSpeed() const { return 570.f + Quality()*.35f + ((Mods & 2) ? 130.f : 0.f); }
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
        if ((Mods >> ExpansionSlots()) != 0) { Swap(Parts[Slot],Replacement); return false; }
        RefreshParts();
    }
    else
    {
        const int32 Index=Slot-PartCount;
        if (Index<0 || Index>=ExpansionSlots()) return false;
        const int32 Kit = static_cast<int32>(ESurvivalItem::PannierRack) + Index;
        const bool bInstalled = (Mods & (1<<Index)) != 0;
        if (!bInstalled && Cargo[Kit] < 1) return false;
        if (bInstalled)
        {
            int32 Total=0; for (int32 Count : Cargo) Total+=Count;
            if (Total+1 > (Index==0 ? 32 : CargoLimit())) return false;
        }
        Cargo[Kit] += bInstalled ? 1 : -1;
        Mods ^= 1<<Index;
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
    Rider=nullptr; ForceNetUpdate();
}
void ASurvivalBicycle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ASurvivalBicycle,Rider); DOREPLIFETIME(ASurvivalBicycle,LockOwner);
    DOREPLIFETIME(ASurvivalBicycle,Revision);
    DOREPLIFETIME(ASurvivalBicycle,Parts); DOREPLIFETIME(ASurvivalBicycle,Spares);
    DOREPLIFETIME(ASurvivalBicycle,Mods); DOREPLIFETIME(ASurvivalBicycle,Cargo);
}
