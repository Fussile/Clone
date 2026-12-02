#include "SurvivalCharacter.h"
#include "SurvivalAcoustics.h"
#include "SurvivalBicycle.h"
#include "SurvivalPower.h"
#include "Camera/CameraComponent.h"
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
enum EBikeAction { Board, Lock, Trunk, Hood, Dismount, ExchangeBikePart, Remove, Deposit, Withdraw };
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
    if (MountedBike && MountedBike->IsElectric())
        return FString::Printf(TEXT("Scooter   %.0f%%   [Space] Brake   [E] Dismount"),100.f*MountedBike->Charge/FMath::Max(1.f,ScooterPower::Capacity(MountedBike->Parts[3])));
    if (MountedBike) return TEXT("[E] Dismount");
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
void ASurvivalCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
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
            const auto& Pouch=Bike->IsElectric() ? ScooterPouch : CarriedBikeParts;
            if (Bike->IsElectric())
                List->AddSlot()[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("Battery   %.1f / %.1f   |   Carry battery, then [P] to place"),Bike->Charge,ScooterPower::Capacity(Bike->Parts[3]))))];
            for (int32 I=0; I<Bike->PartCount; ++I)
            {
                if (!Bike->Parts.IsValidIndex(I) || !Bike->Spares.IsValidIndex(I) || !Pouch.IsValidIndex(I)) continue;
                const int32 Spare=Pouch[I] ? Pouch[I] : Bike->Spares[I];
                const FString Label=FString::Printf(TEXT("%s   Q%d    /    Fit Q%d"),Bike->PartName(I),Bike->Parts[I],Spare);
                List->AddSlot()[SNew(SHorizontalBox)
                    +SHorizontalBox::Slot()[Button(Label,ExchangeBikePart,I,Spare>0)]
                    +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Carry part"),Remove,I,Bike->Parts[I]>0 && (Bike->Mods==0 || (Bike->IsElectric() && I==3)) && !Pouch[I])]];
            }
            List->AddSlot()[SNew(STextBlock).Text(FText::FromString(TEXT("Expansion kits are stored in the trunk.")))];
            for (int32 I=0; I<Bike->ModCount; ++I)
            {
                const bool Open=I<Bike->ExpansionSlots() || (Bike->Mods & (1<<I));
                const FString Label=FString::Printf(TEXT("%s   /   %s"),Bike->ModName(I),Open ?
                    ((Bike->Mods & (1<<I)) ? TEXT("Uninstall") : TEXT("Install")) : (I==0 ? TEXT("Requires Q250") : TEXT("Requires Q850")));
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
        if (Action==Deposit) { PendingFieldItem=Item; ChangeItemCount(Item,-1); SyncPack(); }
    }
    ServerBikeAction(Bike,BikeContact,Action,Slot,Bike->Revision);
    if (Action==Board || Action==Lock) CloseBicycleMenu();
}
void ASurvivalCharacter::ServerBikeAction_Implementation(ASurvivalBicycle* Bike,FVector_NetQuantize10 Point,int32 Action,int32 Slot,int32 Revision)
{
    if (Action==Dismount && MountedBike && MountedBike==Bike)
    {
        USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Gear, Bike->GetActorLocation());
        Bike->Park();
        SetActorLocation(GetActorLocation()+GetActorRightVector()*75, true);
        MountedBike=nullptr; OnRep_MountedBike(); ForceNetUpdate(); return;
    }
    const bool Access=!MountedBike && CanReachBike(Bike,Point) && Bike->CanAccess(*this);
    if (Action==Deposit || Action==Withdraw)
    {
        const bool OK=Access && Slot>=0 && Slot<static_cast<int32>(ESurvivalItem::Count)
            && Bike->TransferCargo(static_cast<ESurvivalItem>(Slot),Action==Deposit);
        ClientFieldResult(OK,OK && Action==Withdraw ? static_cast<uint8>(Slot) : static_cast<uint8>(ESurvivalItem::None));
        return;
    }
    if (!Access) return;
    if (Action==Lock) Bike->ToggleLock(*this);
    if (Action==Board && Bike->CanRide() && !bWaterSwimming && GetCharacterMovement()->IsMovingOnGround())
    {
        SetStance(EStance::Standing);
        if (bIsCrouched) return;
        SetActorLocation(Bike->GetActorLocation()+FVector::UpVector*36,true);
        USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Gear, Bike->GetActorLocation());
        Bike->Mount(*this); MountedBike=Bike; OnRep_MountedBike(); ForceNetUpdate();
    }
    if ((Action!=ExchangeBikePart && Action!=Remove) || Bike->Revision!=Revision) return;
    auto& Pouch=Bike->IsElectric() ? ScooterPouch : CarriedBikeParts;
    const bool bFromPouch=Slot==3 && (Action==Remove || Pouch[3]>0);
    if (Bike->Service(Slot,Action==Remove,Pouch))
    {
        USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Metal, Bike->GetActorLocation());
        if (Bike->IsElectric() && Slot==3)
        {
            float& Other=bFromPouch ? PouchCharge : Bike->SpareCharge;
            Swap(Other,Bike->Charge);
            Bike->ForceNetUpdate(); ForceNetUpdate();
        }
    }
    else if (auto* PC=Cast<APlayerController>(Controller)) PC->ClientMessage(TEXT("Unload cargo or remove incompatible mods first."));
}
