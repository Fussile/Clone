#include "SurvivalCharacter.h"
#include "SurvivalAcoustics.h"
#include "SurvivalBicycle.h"
#include "SurvivalSupplyCrate.h"
#include "SurvivalPower.h"
#include "SurvivalWildlife.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
constexpr float ElectricalReach=260.f;
enum EDeviceAction : uint8 { UseDevice, PackDevice, AddFuel, AddRaw, RepairEngine, AddCell };
using I = ESurvivalItem;
bool IsPowerKit(I Item) { return Item==I::SolarKit || Item==I::GeneratorKit; }
I KitFor(EPowerUnit Type)
{
    return Type==EPowerUnit::Solar ? I::SolarKit : Type==EPowerUnit::Generator ? I::GeneratorKit : I::WorkLamp;
}
bool CanSupportPower(const FHitResult& Hit)
{
    return Hit.ImpactNormal.Z>=.75 && !Cast<APawn>(Hit.GetActor()) && !Cast<ASurvivalPower>(Hit.GetActor())
        && !Cast<ASurvivalBicycle>(Hit.GetActor()) && !Cast<ASurvivalWildlife>(Hit.GetActor());
}
}
void ASurvivalCharacter::ReleaseJumpOrBrake()
{
    StopJumping();
    bDriveBrake=false;
}
FString ASurvivalCharacter::PowerPrompt() const
{
    FHitResult Hit;
    if (FindWorldAimHit(ElectricalReach,Hit) && HasReachTo(Hit.ImpactPoint,ElectricalReach))
    {
        if (const auto* Car=Cast<ASurvivalSupplyCrate>(Hit.GetActor()); Car && Car->HasSalvageFuel() && GetHotbarItem(ActiveHotbarSlot)==I::SiphonKit)
            return TEXT("[Shift+E] Siphon low-quality benzine   [E] Search car");
        if (const auto* Device=Cast<ASurvivalPower>(Hit.GetActor()))
        {
            if (!Device->CanUse(GetPlayerState())) return Device->Label()+TEXT(" (owned)");
            if (Device->Type()==EPowerUnit::Battery)
                return Device->Label()+(WireStart ? TEXT("   [E] Connect / disconnect wire") : TEXT("   [E] Pick up battery"));
            return Device->Label()+TEXT("   [E] Start / cancel wire   [Alt+E] Pack")
                +(Device->Type()==EPowerUnit::Generator ? TEXT("   [Shift+E] Refuel   [Ctrl+E] Service with gear") : TEXT(""));
        }
        if (Cast<ASurvivalBicycle>(Hit.GetActor())) return {};
    }
    if (WireStart) return TEXT("Wire selected   [E] on a placed battery to connect");
    if (IsPowerKit(GetHotbarItem(ActiveHotbarSlot)) || (GetHotbarItem(ActiveHotbarSlot)==I::None && ScooterPouch.IsValidIndex(3) && ScooterPouch[3]>0))
        return TEXT("[P] Place electrical equipment on ground or floor");
    return {};
}
bool ASurvivalCharacter::PowerInteract(const FHitResult& Hit)
{
    auto* Device=Cast<ASurvivalPower>(Hit.GetActor());
    auto* PC=Cast<APlayerController>(Controller);
    if (!PC) return false;
    if (auto* Car=Cast<ASurvivalSupplyCrate>(Hit.GetActor()); Car && Car->HasSalvageFuel() && PC->IsInputKeyDown(EKeys::LeftShift))
    {
        if (GetHotbarItem(ActiveHotbarSlot)!=I::SiphonKit) FieldMessage(TEXT("Equip a siphoning kit."));
        else if (!HasRoomForExchange({}, ESurvivalItem::RawBenzine, 1)) FieldMessage(TEXT("Make room for a can of benzine."));
        else if (!bFieldRequestPending)
        {
            bFieldRequestPending=true;
            ServerSiphon(Car, Hit.ImpactPoint);
        }
        return true;
    }
    if (!Device) return false;
    uint8 Action=UseDevice;
    if (PC->IsInputKeyDown(EKeys::LeftAlt))
    {
        if (Device->Type()!=EPowerUnit::Battery)
        {
            if (bFieldRequestPending) return true;
            if (!HasRoomForExchange({},KitFor(Device->Type()),1))
            {
                FieldMessage(TEXT("Make room for the equipment in your pack."));
                return true;
            }
            bFieldRequestPending=true;
        }
        Action=PackDevice;
    }
    else if (Device->Type()==EPowerUnit::Generator &&
        (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::LeftControl)))
    {
        if (bFieldRequestPending) return true;
        const bool Repair=PC->IsInputKeyDown(EKeys::LeftControl);
        const I Fuel=GetItemCount(I::Benzine)>0 ? I::Benzine : GetItemCount(I::RawBenzine)>0 ? I::RawBenzine : I::FuelCell;
        const I Cost=Repair ? I::Gear : Fuel;
        if (GetItemCount(Cost)<1)
        {
            FieldMessage(Repair ? TEXT("Requires a gear.") : TEXT("Requires benzine or a power cell."));
            return true;
        }
        Action=Repair ? RepairEngine : Cost==I::Benzine ? AddFuel : Cost==I::RawBenzine ? AddRaw : AddCell;
        PendingFieldItem=Cost;
        bFieldRequestPending=true;
        ChangeItemCount(Cost,-1);
        SyncPack();
    }
    ServerPowerInteract(Device,Hit.ImpactPoint,Action);
    return true;
}
void ASurvivalCharacter::ServerSiphon_Implementation(ASurvivalSupplyCrate* Car,FVector_NetQuantize10 Point)
{
    FHitResult Hit;
    const bool Success=HealthPoints>0 && !MountedBike && IsValid(Car) &&
        VisibleFieldTool==static_cast<uint8>(I::SiphonKit) &&
        TraceBuildContact(Point, ElectricalReach, false, Hit) && Hit.GetActor()==Car && Car->Siphon();
    if (Success) USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Splash, Point);
    ClientFieldResult(Success, static_cast<uint8>(ESurvivalItem::RawBenzine));
}

void ASurvivalCharacter::ServerPowerInteract_Implementation(ASurvivalPower* Device,FVector_NetQuantize10 Point,uint8 Action)
{
    FHitResult Hit;
    const bool Allowed=HealthPoints>0 && !MountedBike && IsValid(Device) && Device->CanUse(GetPlayerState())
        && TraceBuildContact(Point,ElectricalReach,false,Hit) && Hit.GetActor()==Device;
    if (Action==AddFuel || Action==AddRaw || Action==AddCell || Action==RepairEngine)
    {
        const bool Fueled=Allowed && (Action==RepairEngine ? Device->Service() : Device->Refuel(Action==AddRaw));
        if (Fueled) USurvivalAcoustics::WorldEvent(this,Action==RepairEngine ? ESurvivalSound::Metal : ESurvivalSound::Splash,Point);
        ClientFieldResult(Fueled,static_cast<uint8>(ESurvivalItem::None));
        return;
    }
    if (!Allowed)
    {
        if (Action==PackDevice) ClientFieldResult(false,static_cast<uint8>(I::None));
        return;
    }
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
    else if (Action==PackDevice)
    {
        FSurvivalLootSlot Kit;
        Kit.ItemId=static_cast<uint8>(KitFor(Device->Type()));
        Kit.Count=1;
        if (Device->Type()==EPowerUnit::Generator) Kit.Generator=Device->PackGenerator();
        if (WireStart==Device) WireStart=nullptr;
        Device->Destroy();
        ClientReceiveLoot({Kit}, INDEX_NONE, false);
        ClientFieldResult(true,static_cast<uint8>(I::None));
    }
    else if (Action==UseDevice)
    {
        WireStart=(WireStart==Device ? nullptr : Device);
        USurvivalAcoustics::WorldEvent(this,ESurvivalSound::Switch,Point);
    }
    ForceNetUpdate();
}
bool ASurvivalCharacter::ElectricalPlacement(FHitResult& Hit) const
{
    if (!FindWorldAimHit(ElectricalReach,Hit) || !HasReachTo(Hit.ImpactPoint,ElectricalReach) || !CanSupportPower(Hit)) return false;
    const FVector Center=Hit.ImpactPoint+FVector(0,0,PreviewExtent.Z+2.);
    return !GetWorld()->OverlapBlockingTestByChannel(Center, FRotator(0,GetActorRotation().Yaw,0).Quaternion(),
        ECC_Visibility, FCollisionShape::MakeBox(PreviewExtent));
}

void ASurvivalCharacter::UpdatePowerPreview()
{
    const I Held=GetHotbarItem(ActiveHotbarSlot);
    const bool Show=IsPowerKit(Held) && HealthPoints>0 && !MountedBike && !BikeWidget && !bInventoryOpen &&
        !HasOpenContainer() && !bBuildMode && !bFieldRequestPending;
    if (!Show)
    {
        if (PowerPreview) PowerPreview->SetVisibility(false);
        return;
    }
    if (!PowerPreview)
    {
        PowerPreview=NewObject<UStaticMeshComponent>(this);
        AddInstanceComponent(PowerPreview);
        PowerPreview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        PowerPreview->SetCanEverAffectNavigation(false);
        PowerPreview->SetCastShadow(false);
        PowerPreview->RegisterComponent();
    }
    if (Held!=PreviewKit)
    {
        const auto Type=Held==I::SolarKit ? EPowerUnit::Solar : EPowerUnit::Generator;
        PreviewExtent=ASurvivalPower::ConfigureModel(Type,*PowerPreview);
        PreviewOffset=PowerPreview->GetRelativeLocation();
        auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Art/Crossroads/Building/M_BuildPlan.M_BuildPlan"));
        for (int32 Slot=0; Slot<PowerPreview->GetNumMaterials(); ++Slot) PowerPreview->SetMaterial(Slot,Material);
        PreviewKit=Held;
    }
    FHitResult Hit;
    const bool Clear=!PreviewExtent.IsNearlyZero() && ElectricalPlacement(Hit);
    PowerPreview->SetVisibility(Clear);
    if (Clear)
    {
        const FRotator Facing(0,GetActorRotation().Yaw,0);
        PowerPreview->SetWorldLocationAndRotation(Hit.ImpactPoint+FVector(0,0,PreviewExtent.Z+2.)+Facing.RotateVector(PreviewOffset),Facing);
    }
}

void ASurvivalCharacter::PlaceElectrical()
{
    if (HealthPoints<=0 || MountedBike || BikeWidget || bInventoryOpen || HasOpenContainer() || bBuildMode || bFieldRequestPending) return;
    const I Item=GetHotbarItem(ActiveHotbarSlot);
    FHitResult Hit;
    if (IsPowerKit(Item))
    {
        UpdatePowerPreview();
        if (!ElectricalPlacement(Hit)) { FieldMessage(TEXT("Aim at a clear, level surface.")); return; }
        auto& Slot=Toolbelt[ActiveHotbarSlot];
        PendingGenerator=Slot.Generator;
        PendingFieldItem=Item;
        bFieldRequestPending=true;
        if (--Slot.Count==0) Slot={};
        ChangeItemCount(Item,-1);
        ServerPlaceElectrical(Hit.ImpactPoint, static_cast<uint8>(Item),PendingGenerator);
        SyncPack();
    }
    else if (Item==I::None && ScooterPouch.IsValidIndex(3) && ScooterPouch[3]>0 && FindWorldAimHit(ElectricalReach,Hit))
        ServerPlaceElectrical(Hit.ImpactPoint, static_cast<uint8>(I::BaseBattery),{});
}

void ASurvivalCharacter::ServerPlaceElectrical_Implementation(FVector_NetQuantize10 Point,uint8 ItemId,FStoredGenerator Generator)
{
    const I Item=static_cast<I>(ItemId);
    const bool Battery=Item==I::BaseBattery;
    FHitResult Hit;
    ASurvivalPower* Device=nullptr;
    if (FMath::IsFinite(Generator.Fuel) && FMath::IsFinite(Generator.Raw) && FMath::IsFinite(Generator.Condition) &&
        HealthPoints>0 && !MountedBike && ((IsPowerKit(Item) && VisibleFieldTool==ItemId) || (Battery && ScooterPouch.IsValidIndex(3) && ScooterPouch[3]>0))
        && TraceBuildContact(Point,ElectricalReach,false,Hit) && CanSupportPower(Hit))
    {
        const auto Type=Battery ? EPowerUnit::Battery : Item==I::SolarKit ? EPowerUnit::Solar : EPowerUnit::Generator;
        Device=ASurvivalPower::Place(*GetWorld(),Hit.ImpactPoint,FRotator(0,GetActorRotation().Yaw,0),Type,
            Battery ? ScooterPouch[3] : 0,Battery ? PouchCharge : 0.f,GetPlayerState());
        if (Device)
        {
            if (Battery) { ScooterPouch[3]=0; PouchCharge=0; }
            if (Type==EPowerUnit::Generator) Device->UnpackGenerator(Generator);
            USurvivalAcoustics::WorldEvent(this,ESurvivalSound::Build,Device->GetActorLocation());
            ForceNetUpdate();
        }
    }
    if (!Battery) ClientFieldResult(Device!=nullptr,static_cast<uint8>(I::None));
}
