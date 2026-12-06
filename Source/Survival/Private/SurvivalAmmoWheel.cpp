#include "SurvivalCharacter.h"
#include "SurvivalArsenal.h"
#include "SurvivalWheelDirection.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"

class FSurvivalWheelMouse final : public IInputProcessor
{
public:
    explicit FSurvivalWheelMouse(UGameViewportClient* InViewport) : Viewport(InViewport) {}

    const TCHAR* GetDebugName() const override { return TEXT("SurvivalAmmoWheel"); }
    void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
    bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent& Event) override
    {
        if (!Viewport.IsValid() || !Viewport->Viewport || !Viewport->Viewport->HasFocus() || Event.IsTouchEvent())
            return false;
        const auto Delta = Event.GetCursorDelta();
        Offset = SurvivalWheelDirection::Move(Offset, {Delta.X, Delta.Y});
        return true;
    }

    SurvivalWheelDirection::Point Offset{};
private:
    TWeakObjectPtr<UGameViewportClient> Viewport;
};

bool ASurvivalCharacter::CanChooseLoad() const
{
    const auto* PC = Cast<APlayerController>(GetController());
    const auto* Local = PC ? PC->GetLocalPlayer() : nullptr;
    return Local && Local->ViewportClient && Local->ViewportClient->Viewport &&
        Local->ViewportClient->Viewport->HasFocus() && !PC->bShowMouseCursor &&
        HealthPoints > 0 && !bInventoryOpen && !bBuildMode && !HasOpenContainer() && !MountedBike &&
        !BikeWidget.IsValid() && FitModel == INDEX_NONE && Consuming == ESurvivalItem::None &&
        (IsSidearmSelected() || IsRifleSelected()) && FindAmmoLoad(ActiveAmmo()) &&
        GetWeaponAssembly(GetHotbarItem(ActiveHotbarSlot)).IsComplete();
}

void ASurvivalCharacter::ReloadHeldFirearm()
{
    if (IsRifleSelected()) ReloadRifle();
    else if (IsSidearmSelected()) StartReload();
}

void ASurvivalCharacter::CancelReloadGesture()
{
    if (WheelMouse && FSlateApplication::IsInitialized())
        FSlateApplication::Get().UnregisterInputPreProcessor(WheelMouse);
    WheelMouse.Reset();
    WheelItems.Reset();
    WheelWeaponId = QueuedReloadId = INDEX_NONE;
}

void ASurvivalCharacter::UpdateReloadGesture()
{
    if (WheelWeaponId == INDEX_NONE && QueuedReloadId == INDEX_NONE) return;
    const int32 Held = GetToolbeltWeaponId(ActiveHotbarSlot);
    if (!CanChooseLoad() || (WheelWeaponId != INDEX_NONE && Held != WheelWeaponId) ||
        (QueuedReloadId != INDEX_NONE && Held != QueuedReloadId))
    {
        CancelReloadGesture();
        return;
    }
    if (QueuedReloadId != INDEX_NONE)
    {
        if (GetWorld()->GetTimeSeconds() >= (IsRifleSelected() ? RifleReadyAt : NextShotAt))
        {
            QueuedReloadId = INDEX_NONE;
            ReloadHeldFirearm();
        }
        return;
    }
    if (WheelMouse || GetWorld()->GetRealTimeSeconds() < WheelOpensAt) return;
    if (GetAimCamera().GetForwardVector().Z > -.70710678 || !FSlateApplication::IsInitialized())
    {
        CancelReloadGesture();
        return;
    }
    const auto* Current = FindAmmoLoad(ActiveAmmo());
    for (const auto& Option : AmmoLoads)
        if (Option.Family == Current->Family) WheelItems.Add(Option.Item);
    auto* PC = CastChecked<APlayerController>(GetController());
    WheelMouse = MakeShared<FSurvivalWheelMouse>(PC->GetLocalPlayer()->ViewportClient);
    FSlateApplication::Get().RegisterInputPreProcessor(WheelMouse, 0);
    ReleaseAim();
    ReleaseTrigger();
}

int32 ASurvivalCharacter::GetAmmoWheelSelection() const
{
    return WheelMouse ? SurvivalWheelDirection::Nearest(WheelMouse->Offset, WheelItems.Num()) : INDEX_NONE;
}

bool ASurvivalCharacter::SetWeaponLoad(ESurvivalItem Item)
{
    const int32 Id = GetToolbeltWeaponId(ActiveHotbarSlot);
    const auto* Current = FindAmmoLoad(ActiveAmmo());
    const auto* Next = FindAmmoLoad(Item);
    if (!WeaponItems.IsValidIndex(Id) || !Current || !Next || Current->Family != Next->Family) return false;
    if (Current->Item == Item) return true;
    auto& Gun = WeaponItems[Id];
    if (Gun.Ammo && !HasRoomForExchange({}, Current->Item, Gun.Ammo))
    {
        FieldMessage(TEXT("Make room in the backpack for the loaded rounds."));
        return false;
    }
    ReloadCompleteAt = RifleReloadAt = -1.;
    ChangeItemCount(Current->Item, Gun.Ammo);
    Gun.Ammo = 0;
    Gun.Load = Item;
    SyncPack();
    return true;
}

void ASurvivalCharacter::FinishReloadGesture()
{
    if (WheelWeaponId == INDEX_NONE) return;
    const bool Valid = CanChooseLoad() && GetToolbeltWeaponId(ActiveHotbarSlot) == WheelWeaponId;
    const bool Tap = !WheelMouse && GetWorld()->GetRealTimeSeconds() < WheelOpensAt;
    const int32 Index = GetAmmoWheelSelection();
    const auto Choice = WheelItems.IsValidIndex(Index) ? WheelItems[Index] : ESurvivalItem::None;
    CancelReloadGesture();
    if (!Valid) return;
    if (Tap) { ReloadHeldFirearm(); return; }
    if (Choice == ESurvivalItem::None || !SetWeaponLoad(Choice)) return;
    if (GetItemCount(Choice) == 0)
    {
        FieldMessage(FString::Printf(TEXT("%s selected. No reserve ammunition."), SurvivalItemName(Choice)));
        return;
    }
    QueuedReloadId = GetToolbeltWeaponId(ActiveHotbarSlot);
    UpdateReloadGesture();
}
