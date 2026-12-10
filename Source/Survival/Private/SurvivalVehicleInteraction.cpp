#include "SurvivalCharacter.h"
#include "SurvivalAcoustics.h"
#include "SurvivalBicycle.h"
#include "SurvivalPower.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
enum EBikeAction { Board, Lock, Trunk, Hood, Dismount, ExchangeBikePart, Remove, Deposit, Withdraw, FillTank, FitBattery, CarryBattery };
constexpr float Reach = 260.f;
class SBicyclePanel : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SBicyclePanel) {}
        SLATE_DEFAULT_SLOT(FArguments, Content)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args, ASurvivalCharacter* Player)
    {
        Character=Player;
        ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Center)[Args._Content.Widget];
    }
    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FReply OnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override
    {
        if (Event.GetKey()==EKeys::Escape || (Event.GetKey()==EKeys::E && !Event.IsRepeat()))
        {
            if (Character.IsValid()) Character->CloseBicycleMenu();
            return FReply::Handled();
        }
        return SCompoundWidget::OnPreviewKeyDown(Geometry,Event);
    }
private:
    TWeakObjectPtr<ASurvivalCharacter> Character;
};
}
bool ASurvivalCharacter::CanReachBike(const ASurvivalBicycle* Bike, FVector Point) const
{
    if (!IsValid(Bike) || Point.ContainsNaN() || HealthPoints<=0) return false;
    const FVector Eyes=FirstPersonCamera->GetComponentLocation();
    if (FVector::DistSquared(Eyes,Point)>FMath::Square(Reach+1)) return false;
    FHitResult Hit;
    return GetWorld()->LineTraceSingleByChannel(Hit,Eyes,Point+(Point-Eyes).GetSafeNormal()*4,ECC_Visibility,
        FCollisionQueryParams(SCENE_QUERY_STAT(BicycleUse),false,this)) && Hit.GetActor()==Bike;
}
FString ASurvivalCharacter::BicyclePrompt() const
{
    if (MountedBike)
    {
        const FString Power=MountedBike->IsElectric() ? FString::Printf(TEXT("   Battery %.0f%%"),
            100.f*MountedBike->Charge/FMath::Max(1.f,ScooterPower::Capacity(MountedBike->BatteryQuality()))) :
            MountedBike->Kind()!=VehicleDynamics::Kind::Bicycle ? FString::Printf(TEXT("   Benzine %.0f%%"),MountedBike->Benzine) : FString();
        return FString(MountedBike->VehicleName())+Power+(MountedBike->IsAircraft() ?
            TEXT("   [W/S] Forward / back   [A/D] Turn   [Space/C] Climb / descend   [E] Exit") :
            TEXT("   [W/S] Drive / reverse   [A/D] Steer   [Space] Brake   [E] Dismount"));
    }
    if (BikeWidget || bBuildMode || bInventoryOpen || HasOpenContainer()) return {};
    FHitResult Hit;
    const FString Electrical=PowerPrompt();
    if (!Electrical.IsEmpty()) return Electrical;
    if (!FindWorldAimHit(Reach,Hit) || !HasReachTo(Hit.ImpactPoint,Reach)) return {};
    const auto* Bike=Cast<ASurvivalBicycle>(Hit.GetActor());
    if (!Bike) return {};
    if (Bike->Rider) return FString(Bike->VehicleName())+TEXT(" (occupied)");
    if (!Bike->CanAccess(*this)) return FString(Bike->VehicleName())+TEXT(" (locked)");
    return FString(Bike->VehicleName())+TEXT("   [E] Board   [Hold E] Options");
}
void ASurvivalCharacter::ReleaseInteract()
{
    if (BikePressTime<0.) return;
    const bool bHeld=GetWorld()->GetTimeSeconds()-BikePressTime>=.35;
    BikePressTime=-1.;
    if (!CanReachBike(TargetBike.Get(),BikeContact)) return;
    if (bHeld) OpenBikePage(1);
    else BikeChoice(Board);
}
void ASurvivalCharacter::OnRep_MountedBike()
{
    DriveThrottle=DriveTurn=DriveLift=0.f; bDriveBrake=false; NextDriveInput=0.;
    bUseControllerRotationYaw=MountedBike==nullptr;
    GetCapsuleComponent()->SetCollisionEnabled(MountedBike ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
    if (MountedBike)
    {
        GetCharacterMovement()->DisableMovement();
        LastRideYaw=MountedBike->GetActorRotation().Yaw;
        if (IsLocallyControlled() && Controller)
        {
            FRotator View=Controller->GetControlRotation(); View.Yaw=LastRideYaw; Controller->SetControlRotation(View);
        }
    }
    else if (HealthPoints>0) GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    ReleaseTrigger();
    bAimHeld=false;
    UpdateSidearmView();
}
void ASurvivalCharacter::BikeTick()
{
    if (HasAuthority() && MountedBike && (HealthPoints<=0 || !Controller || bWaterSwimming))
    {
        MountedBike->Park(); MountedBike=nullptr; OnRep_MountedBike();
    }
    if (MountedBike && IsLocallyControlled() && Controller)
    {
        const float Heading=MountedBike->GetActorRotation().Yaw;
        FRotator View=Controller->GetControlRotation();
        View.Yaw+=FMath::FindDeltaAngleDegrees(LastRideYaw,Heading); Controller->SetControlRotation(View); LastRideYaw=Heading;
        const double Now=GetWorld()->GetTimeSeconds();
        if (Now>=NextDriveInput)
        {
            NextDriveInput=Now+.05;
            ServerDriveVehicle(MountedBike,DriveThrottle,DriveTurn,DriveLift,bDriveBrake);
        }
    }
    if (!IsLocallyControlled() || (BikePressTime<0 && !BikeWidget)) return;
    if (bInventoryOpen || HasOpenContainer() || !CanReachBike(TargetBike.Get(),BikeContact)
        || (BikePage>1 && !TargetBike->CanAccess(*this)))
    {
        CloseBicycleMenu(); return;
    }
    if (BikePressTime>=0 && GetWorld()->GetTimeSeconds()-BikePressTime>=.35)
    {
        BikePressTime=-1.; OpenBikePage(1);
    }
    else if (BikeWidget && BikeRevision!=TargetBike->Revision) OpenBikePage(BikePage);
}
void ASurvivalCharacter::ServerDriveVehicle_Implementation(ASurvivalBicycle* Vehicle,float Throttle,float Turn,float Lift,bool Brake)
{
    if (Vehicle && MountedBike==Vehicle && Vehicle->Rider==this && HealthPoints>0)
        Vehicle->SetDriveInput(Throttle,Turn,Lift,Brake);
}

void ASurvivalCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
    CancelReloadGesture();
    if (HasAuthority() && MountedBike) MountedBike->Park();
    CloseBicycleMenu();
    Super::EndPlay(Reason);
}
void ASurvivalCharacter::CloseBicycleMenu()
{
    BikePressTime=-1.; TargetBike.Reset(); BikePage=0;
    if (!BikeWidget) return;
    if (auto* Viewport=GetWorld()->GetGameViewport()) Viewport->RemoveViewportWidgetContent(BikeWidget.ToSharedRef());
    BikeWidget.Reset();
    if (auto* PC=Cast<APlayerController>(Controller))
    {
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor=false;
    }
}
void ASurvivalCharacter::OpenBikePage(int32 Page)
{
    auto* Bike=TargetBike.Get();
    auto* PC=Cast<APlayerController>(Controller);
    auto* Viewport=GetWorld()->GetGameViewport();
    if (!Bike || !PC || !Viewport) return;
    if (BikeWidget) Viewport->RemoveViewportWidgetContent(BikeWidget.ToSharedRef());
    BikePage=Page; BikeRevision=Bike->Revision;
    TSharedRef<SVerticalBox> Rows=SNew(SVerticalBox);
    auto Button=[this](FString Label,int32 Action,int32 Slot=0,bool bEnabled=true)
    {
        return SNew(SButton).IsEnabled(bEnabled).HAlign(HAlign_Center).Text(FText::FromString(Label))
            .OnClicked_Lambda([this,Action,Slot](){ BikeChoice(Action,Slot); return FReply::Handled(); });
    };
    if (Page==1)
    {
        TSharedRef<SConstraintCanvas> Wheel=SNew(SConstraintCanvas);
        auto Wedge=[&](float X,float Y,const TCHAR* Name,int32 Action,bool Enabled)
        {
            Wheel->AddSlot().Offset(FMargin(X,Y,142,48)).Alignment(FVector2D::ZeroVector)
                [Button(Name,Action,0,Enabled)];
        };
        const bool Access=Bike->CanAccess(*this);
        Wedge(144,0,TEXT("Board"),Board,Access && Bike->CanRide());
        Wedge(288,63,TEXT("Open trunk"),Trunk,Access);
        Wedge(144,126,TEXT("Open hood"),Hood,Access);
        Wedge(0,63,Bike->LockOwner ? TEXT("Unlock") : TEXT("Lock"),Lock,Access);
        Rows->AddSlot().AutoHeight()[SNew(SBox).WidthOverride(430).HeightOverride(174)[Wheel]];
    }
    else
    {
        const FString Title=Page==2 ? FString::Printf(TEXT("%s trunk   |   %d unit capacity"),Bike->VehicleName(),Bike->CargoLimit())
            : FString::Printf(TEXT("%s hood   |   Quality %d   |   %d expansion slots"),Bike->VehicleName(),Bike->Quality(),Bike->ExpansionSlots());
        Rows->AddSlot().AutoHeight().Padding(6)[SNew(STextBlock).Text(FText::FromString(Title))];
        TSharedRef<SScrollBox> List=SNew(SScrollBox);
        Rows->AddSlot().AutoHeight()[SNew(SBox).MaxDesiredHeight(360)[List]];
        if (Page==3)
        {
            using Kind=VehicleDynamics::Kind;
            const auto K=Bike->Kind();
            if (Bike->HasBatteryBay())
                List->AddSlot()[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("Battery   %.1f / %.1f   |   Carry battery, then [P] to place"),Bike->Charge,ScooterPower::Capacity(Bike->BatteryQuality()))))];
            if (Bike->CanConvert())
            {
                List->AddSlot()[Button(TEXT("Carry conversion battery"),CarryBattery,0,Bike->ConversionBattery>0 && ScooterPouch[3]==0)];
                List->AddSlot()[Button(TEXT("Fit carried battery"),FitBattery,0,ScooterPouch[3]>0)];
            }
            if (!Bike->IsElectric() && K!=Kind::Bicycle)
                for (auto Grade : {ESurvivalItem::Benzine, ESurvivalItem::RawBenzine})
                {
                    const int32 Index=static_cast<int32>(Grade);
                    List->AddSlot()[Button(FString::Printf(TEXT("Add %s   |   Tank %.0f%%"),SurvivalItemName(Grade),Bike->Benzine),
                        FillTank,Index,Bike->Benzine<100.f && Bike->Cargo[Index]>0)];
                }
            for (int32 I=0; I<Bike->PartCount; ++I)
            {
                const bool StandardBattery=K==Kind::Scooter || (K==Kind::Quadrotor && I==3);
                const auto& Pouch=StandardBattery ? ScooterPouch : K==Kind::Bicycle ? CarriedBikeParts : FleetPouch;
                const int32 PouchIndex=I+((StandardBattery || K==Kind::Bicycle) ? 0 : (static_cast<int32>(K)-2)*Bike->PartCount);
                if (!Bike->Parts.IsValidIndex(I) || !Bike->Spares.IsValidIndex(I) || !Pouch.IsValidIndex(PouchIndex)) continue;
                const int32 Spare=Pouch[PouchIndex] ? Pouch[PouchIndex] : Bike->Spares[I];
                const FString Label=FString::Printf(TEXT("%s   Q%d    /    Fit Q%d"),Bike->PartName(I),Bike->Parts[I],Spare);
                List->AddSlot()[SNew(SHorizontalBox)
                    +SHorizontalBox::Slot()[Button(Label,ExchangeBikePart,I,Spare>0)]
                    +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Carry part"),Remove,I,Bike->Parts[I]>0 && (Bike->Mods==0 || (StandardBattery && I==3)) && !Pouch[PouchIndex])]];
            }
            List->AddSlot()[SNew(STextBlock).Text(FText::FromString(TEXT("Expansion kits are stored in the trunk.")))];
            for (int32 I=0; I<Bike->ModCount(); ++I)
            {
                const bool Open=Bike->Quality()>=Bike->ModThreshold(I) || (Bike->Mods & (1<<I));
                const FString Label=FString::Printf(TEXT("%s   /   %s"),Bike->ModName(I),Open ?
                    ((Bike->Mods & (1<<I)) ? TEXT("Uninstall") : TEXT("Install")) : (Bike->ModThreshold(I)==250 ? TEXT("Requires Q250") : TEXT("Requires Q850")));
                List->AddSlot()[Button(Label,ExchangeBikePart,Bike->PartCount+I,Open)];
            }
        }
        else
        {
            for (int32 I=0; I<Bike->Cargo.Num(); ++I)
            {
                const auto Item=static_cast<ESurvivalItem>(I);
                if (!Bike->AcceptsCargo(Item)) continue;
                const int32 Owned=GetItemCount(Item), Stored=Bike->Cargo[I];
                if (!Owned && !Stored) continue;
                List->AddSlot()[SNew(SHorizontalBox)
                    +SHorizontalBox::Slot()[SNew(STextBlock).Text(FText::FromString(SurvivalItemName(Item)))]
                    +SHorizontalBox::Slot().AutoWidth()[Button(FString::Printf(TEXT("Store (%d)"),Owned),Deposit,I,Owned>0)]
                    +SHorizontalBox::Slot().AutoWidth()[Button(FString::Printf(TEXT("Take (%d)"),Stored),Withdraw,I,Stored>0)]];
            }
        }
    }
    Rows->AddSlot().AutoHeight().Padding(0,8)[SNew(SButton).HAlign(HAlign_Center).Text(FText::FromString(TEXT("Close")))
        .OnClicked_Lambda([this](){ CloseBicycleMenu(); return FReply::Handled(); })];
    BikeWidget=SNew(SBicyclePanel,this)[SNew(SBorder).Padding(12)[Rows]];
    Viewport->AddViewportWidgetContent(BikeWidget.ToSharedRef(),80);
    FInputModeUIOnly Mode; Mode.SetWidgetToFocus(BikeWidget);
    PC->SetInputMode(Mode); PC->bShowMouseCursor=true;
}
void ASurvivalCharacter::BikeChoice(int32 Action,int32 Slot)
{
    auto* Bike=TargetBike.Get();
    if (!CanReachBike(Bike,BikeContact) || !Bike->CanAccess(*this)) { CloseBicycleMenu(); return; }
    if (Action==Trunk || Action==Hood) { OpenBikePage(Action==Trunk ? 2 : 3); return; }
    if (Action==Deposit || Action==Withdraw)
    {
        const auto Item=static_cast<ESurvivalItem>(Slot);
        if (!Bike->AcceptsCargo(Item) || bFieldRequestPending) return;
        if (Action==Deposit ? GetItemCount(Item)<=0 : !HasRoomForExchange({},Item,1)) return;
        bFieldRequestPending=true;
        if (Action==Deposit)
        {
            if (Item==ESurvivalItem::GeneratorKit)
            {
                auto* Cell=Pack.FindByPredicate([Item](const auto& Entry){ return Entry.Item==Item && Entry.Count>0; });
                if (!Cell)
                    for (auto& SlotCell : Toolbelt)
                        if (SlotCell.Item==Item && SlotCell.Count>0) { Cell=&SlotCell; break; }
                if (!Cell) { bFieldRequestPending=false; return; }
                PendingGenerator=Cell->Generator;
                *Cell={};
            }
            PendingFieldItem=Item;
            ChangeItemCount(Item,-1);
            SyncPack();
        }
    }
    ServerBikeAction(Bike,BikeContact,Action,Slot,Bike->Revision,PendingGenerator);
    if (Action==Board || Action==Lock) CloseBicycleMenu();
}
void ASurvivalCharacter::ServerBikeAction_Implementation(ASurvivalBicycle* Bike,FVector_NetQuantize10 Point,int32 Action,int32 Slot,int32 Revision,FStoredGenerator Generator)
{
    if (Action==Dismount && MountedBike && MountedBike==Bike)
    {
        if (Bike->Rider!=this || HealthPoints<=0) return;
        auto* PC=Cast<APlayerController>(Controller);
        const bool bAirborne = !Bike->IsGrounded();
        if (!bAirborne && !Bike->CanPark())
        {
            if (PC) PC->ClientMessage(TEXT("Slow down to dismount."));
            return;
        }
        const FVector Here = Bike->GetActorLocation();
        const FVector Right = Bike->GetActorRightVector().GetSafeNormal2D();
        const FVector SeatCenter(Here.X, Here.Y, GetActorLocation().Z);
        const float Height = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const auto Capsule = FCollisionShape::MakeCapsule(GetCapsuleComponent()->GetScaledCapsuleRadius(), Height);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(VehicleExit), false, this);
        Query.AddIgnoredActor(Bike);
        for (const float Side : {1.f, -1.f})
        {
            const FVector Offset = Right * Side * Bike->ExitDistance();
            FVector Exit = SeatCenter + Offset;
            if (bAirborne && GetWorld()->SweepTestByChannel(GetActorLocation(), Exit, FQuat::Identity, ECC_Pawn, Capsule, Query))
                continue;
            if (!bAirborne)
            {
                const FVector Beside = Here + Offset;
                FHitResult Floor;
                if (!GetWorld()->LineTraceSingleByChannel(Floor, Beside+FVector::UpVector*90,
                    Beside-FVector::UpVector*160, ECC_Visibility, Query) || Floor.ImpactNormal.Z<.65f) continue;
                Exit = Floor.ImpactPoint + FVector::UpVector*(Height+3.f);
            }
            if (GetWorld()->OverlapBlockingTestByChannel(Exit, FQuat::Identity, ECC_Pawn, Capsule, Query))
                continue;
            const FVector CarryVelocity = bAirborne ? Bike->DriveVelocity() : FVector::ZeroVector;
            USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Gear, Here);
            Bike->Park();
            SetActorLocation(Exit, false, nullptr, ETeleportType::TeleportPhysics);
            MountedBike = nullptr;
            OnRep_MountedBike();
            GetCharacterMovement()->Velocity = CarryVelocity;
            ForceNetUpdate();
            return;
        }
        if (PC) PC->ClientMessage(TEXT("Both exits are blocked."));
        return;
    }
    const bool Access=!MountedBike && CanReachBike(Bike,Point) && Bike->CanAccess(*this);
    if (Action==Deposit || Action==Withdraw)
    {
        const bool OK=Access && Slot>=0 && Slot<static_cast<int32>(ESurvivalItem::Count)
            && Bike->TransferCargo(static_cast<ESurvivalItem>(Slot),Action==Deposit);
        if (OK && Slot==static_cast<int32>(ESurvivalItem::GeneratorKit))
        {
            if (Action==Deposit) Bike->CargoGenerators.Add(Generator);
            else
            {
                FSurvivalLootSlot Kit;
                Kit.Count=1;
                Kit.ItemId=static_cast<uint8>(Slot);
                if (!Bike->CargoGenerators.IsEmpty()) Kit.Generator=Bike->CargoGenerators.Pop();
                ClientReceiveLoot({Kit}, INDEX_NONE, false);
            }
            ClientFieldResult(true,static_cast<uint8>(ESurvivalItem::None));
            return;
        }
        ClientFieldResult(OK,OK && Action==Withdraw ? static_cast<uint8>(Slot) : static_cast<uint8>(ESurvivalItem::None));
        return;
    }
    if (!Access) return;
    if (Action==Lock) Bike->ToggleLock(*this);
    if (Action==Board && Bike->CanRide() && !bWaterSwimming && GetCharacterMovement()->IsMovingOnGround())
    {
        SetStance(EStance::Standing);
        if (bIsCrouched) return;
        USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Gear, Bike->GetActorLocation());
        Bike->Mount(*this); MountedBike=Bike; OnRep_MountedBike(); ForceNetUpdate();
    }
    if (Bike->Revision!=Revision) return;
    if (Action==FillTank) { Bike->RefuelFromCargo(static_cast<ESurvivalItem>(Slot)); return; }
    if (Action==FitBattery || Action==CarryBattery)
    {
        if (Bike->ExchangeBattery(ScooterPouch[3],PouchCharge,Action==CarryBattery)) ForceNetUpdate();
        return;
    }
    if (Action!=ExchangeBikePart && Action!=Remove) return;
    using Kind=VehicleDynamics::Kind;
    const auto K=Bike->Kind();
    const bool StandardBattery=K==Kind::Scooter || (K==Kind::Quadrotor && Slot==3);
    auto& Pouch=StandardBattery ? ScooterPouch : K==Kind::Bicycle ? CarriedBikeParts : FleetPouch;
    const int32 Offset=(StandardBattery || K==Kind::Bicycle) ? 0 : (static_cast<int32>(K)-2)*Bike->PartCount;
    const bool bFromPouch=StandardBattery && Slot==3 && (Action==Remove || ScooterPouch[3]>0);
    if (Bike->Service(Slot,Action==Remove,Pouch,Offset))
    {
        USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Metal, Bike->GetActorLocation());
        if (StandardBattery && Slot==3)
        {
            float& Other=bFromPouch ? PouchCharge : Bike->SpareCharge;
            Swap(Other,Bike->Charge);
            Bike->ForceNetUpdate(); ForceNetUpdate();
        }
    }
    else if (auto* PC=Cast<APlayerController>(Controller)) PC->ClientMessage(TEXT("Unload cargo or remove incompatible mods first."));
}
