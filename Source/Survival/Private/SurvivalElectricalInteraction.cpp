#include "SurvivalCharacter.h"
#include "SurvivalAcoustics.h"
#include "SurvivalBicycle.h"
#include "SurvivalPower.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
constexpr float ElectricalReach=260.f;
enum EDeviceAction : uint8 { UseDevice, PackDevice, AddFuel };
}
void ASurvivalCharacter::ReleaseJumpOrBrake()
{
    StopJumping();
    if (MountedBike && MountedBike->IsElectric()) ServerScooterBrake(false);
}
void ASurvivalCharacter::ServerScooterBrake_Implementation(bool bHeld)
{
    if (MountedBike && MountedBike->IsElectric() && MountedBike->Rider==this)
    {
        MountedBike->bBraking=bHeld;
        MountedBike->ForceNetUpdate();
    }
}
FString ASurvivalCharacter::PowerPrompt() const
{
    FHitResult Hit;
    if (FindWorldAimHit(ElectricalReach,Hit) && HasReachTo(Hit.ImpactPoint,ElectricalReach))
    {
        if (const auto* Device=Cast<ASurvivalPower>(Hit.GetActor()))
        {
            if (!Device->CanUse(GetPlayerState())) return Device->Label()+TEXT(" (owned)");
            if (Device->Type()==EPowerUnit::Battery)
                return Device->Label()+(WireStart ? TEXT("   [E] Connect / disconnect wire") : TEXT("   [E] Pick up battery"));
            return Device->Label()+TEXT("   [E] Start / cancel wire   [Alt+E] Pack")
                +(Device->Type()==EPowerUnit::Generator ? TEXT("   [Shift+E] Add fuel") : TEXT(""));
        }
        if (Cast<ASurvivalBicycle>(Hit.GetActor())) return {};
    }
    if (WireStart) return TEXT("Wire selected   [E] on a placed battery to connect");
    if (PowerKit>=0 || (ScooterPouch.IsValidIndex(3) && ScooterPouch[3]>0))
        return TEXT("[P] Place electrical equipment on ground or floor");
    return {};
}
bool ASurvivalCharacter::PowerInteract(const FHitResult& Hit)
{
    auto* Device=Cast<ASurvivalPower>(Hit.GetActor());
    auto* PC=Cast<APlayerController>(Controller);
    if (!Device || !PC) return false;
    uint8 Action=UseDevice;
    if (PC->IsInputKeyDown(EKeys::LeftAlt)) Action=PackDevice;
    else if (Device->Type()==EPowerUnit::Generator && PC->IsInputKeyDown(EKeys::LeftShift))
    {
        if (bFieldRequestPending || GetItemCount(ESurvivalItem::FuelCell)<1) { FieldMessage(TEXT("Requires a power cell.")); return true; }
        Action=AddFuel; bFieldRequestPending=true; PendingFieldItem=ESurvivalItem::FuelCell;
        ChangeItemCount(PendingFieldItem,-1); SyncPack();
    }
    ServerPowerInteract(Device,Hit.ImpactPoint,Action);
    return true;
}
void ASurvivalCharacter::ServerPowerInteract_Implementation(ASurvivalPower* Device,FVector_NetQuantize10 Point,uint8 Action)
{
    FHitResult Hit;
    const bool Allowed=HealthPoints>0 && !MountedBike && IsValid(Device) && Device->CanUse(GetPlayerState())
        && TraceBuildContact(Point,ElectricalReach,false,Hit) && Hit.GetActor()==Device;
    if (Action==AddFuel)
    {
        const bool Fueled=Allowed && Device->Refuel();
        if (Fueled) USurvivalAcoustics::WorldEvent(this,ESurvivalSound::Splash,Point);
        ClientFieldResult(Fueled,static_cast<uint8>(ESurvivalItem::None));
        return;
    }
    if (!Allowed) return;
    if (Device->Type()==EPowerUnit::Battery)
    {
        if (IsValid(WireStart) && Action==UseDevice)
        {
            if (WireStart->CanUse(GetPlayerState()) && WireStart->Connect(Device))
            {
                WireStart=nullptr;
                USurvivalAcoustics::WorldEvent(this,ESurvivalSound::Switch,Point);
            }
            else if (auto* PC=Cast<APlayerController>(Controller)) PC->ClientMessage(TEXT("Cable reaches up to 12 metres."));
        }
        else if (ScooterPouch[3]==0)
        {
            ScooterPouch[3]=Device->Quality; PouchCharge=Device->Charge;
            for (TActorIterator<ASurvivalPower> It(GetWorld()); It; ++It)
                if (It->Load==Device) { It->Load=nullptr; It->ForceNetUpdate(); }
            Device->Destroy();
        }
    }
    else if (Action==PackDevice && PowerKit<0)
    {
        PowerKit=static_cast<int32>(Device->Type()); PackedFuel=Device->FuelSeconds;
        if (WireStart==Device) WireStart=nullptr;
        Device->Destroy();
    }
    else if (Action==UseDevice)
    {
        WireStart=(WireStart==Device ? nullptr : Device);
        USurvivalAcoustics::WorldEvent(this,ESurvivalSound::Switch,Point);
    }
    ForceNetUpdate();
}
void ASurvivalCharacter::PlaceElectrical()
{
    if (HealthPoints<=0 || MountedBike || BikeWidget || bInventoryOpen || HasOpenContainer()) return;
    FHitResult Hit;
    if ((PowerKit>=0 || ScooterPouch[3]>0) && FindWorldAimHit(ElectricalReach,Hit))
        ServerPlaceElectrical(Hit.ImpactPoint);
}
void ASurvivalCharacter::ServerPlaceElectrical_Implementation(FVector_NetQuantize10 Point)
{
    FHitResult Hit;
    if (HealthPoints<=0 || MountedBike || (PowerKit<0 && ScooterPouch[3]<=0) ||
        !TraceBuildContact(Point,ElectricalReach,false,Hit) || Hit.ImpactNormal.Z<.75f ||
        Cast<APawn>(Hit.GetActor()) || Cast<ASurvivalPower>(Hit.GetActor()) || Cast<ASurvivalBicycle>(Hit.GetActor())) return;
    const auto Type=PowerKit<0 ? EPowerUnit::Battery : static_cast<EPowerUnit>(PowerKit);
    // Place against the validated face, then check the imported housing's actual extent.
    FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* New=GetWorld()->SpawnActor<ASurvivalPower>(Point+FVector::UpVector*100,FRotator(0,GetActorRotation().Yaw,0),Params);
    if (!New) return;
    New->Initialize(Type,Type==EPowerUnit::Battery ? ScooterPouch[3] : 0,PouchCharge,GetPlayerState());
    const auto* Box=CastChecked<UBoxComponent>(New->GetRootComponent());
    const FVector Extent=Box->GetScaledBoxExtent();
    const FVector Center=Hit.ImpactPoint+FVector::UpVector*(Extent.Z+2.);
    if (GetWorld()->OverlapBlockingTestByChannel(Center,New->GetActorQuat(),ECC_Visibility,
        FCollisionShape::MakeBox(Extent),FCollisionQueryParams(SCENE_QUERY_STAT(PlacePower),false,New)))
    { New->Destroy(); return; }
    New->SetActorLocation(Center);
    USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Build, Center);
    if (Type==EPowerUnit::Battery) { ScooterPouch[3]=0; PouchCharge=0; }
    else { New->FuelSeconds=PackedFuel; PackedFuel=0; PowerKit=-1; }
    ForceNetUpdate(); New->ForceNetUpdate();
}
