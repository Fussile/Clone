#pragma once

#include "GameFramework/Character.h"
#include "Engine/NetSerialization.h"
#include "Misc/Optional.h"
#include "SurvivalBuilding.h"
#include "SurvivalVitals.h"
#include "SurvivalFear.h"
#include "SurvivalInjuries.h"
#include "SurvivalPharmacology.h"
#include "SurvivalProgression.h"
#include "SurvivalHordePressure.h"
#include "SurvivalSupplyCrate.h"
#include "SurvivalCharacter.generated.h"

class UTextRenderComponent;
class ASurvivalPower;
class ASurvivalBicycle;
class ASurvivalStation;
class ASurvivalSidearm;
class ASurvivalZombie;
class ASurvivalWorldDoor;
struct FSurvivalFinishedPiece;
class USurvivalAcoustics;
class UAnimSequence;
class UCameraComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class USkeletalMeshComponent;
class UMeshComponent;
class UStaticMeshComponent;
class USpotLightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
struct FPostProcessSettings;
class USpringArmComponent;

UCLASS()
class ASurvivalCharacter : public ACharacter
{
    GENERATED_BODY()

public:
    ASurvivalCharacter(const FObjectInitializer& Initializer = FObjectInitializer::Get());
    USkeletalMeshComponent* ThirdPersonWeaponRig() const;
    FString BicyclePrompt() const;
    FString AttachmentFitSummary() const;
    void CloseBicycleMenu();


    ASurvivalSupplyCrate* FindSupplyCrate(FVector* ImpactPoint = nullptr) const;
    FString LiftPrompt() const;
    ASurvivalWorldDoor* FindWorldDoor(FVector* ImpactPoint = nullptr) const;
    FSurvivalPlanTarget FindPlan() const;
    FSurvivalMaterials GetPlannedCost() const;
    const FSurvivalMaterials& GetInventory() const { return Inventory; }
    const FSurvivalVitals& GetVitals() const { return Vitals; }
    static constexpr int32 HotbarSize = 6;
    ESurvivalItem GetHotbarItem(int32 Slot) const { return Toolbelt[Slot].Item; }
    int32 GetToolbeltCount(int32 Slot) const { return Toolbelt[Slot].Count; }
    int32 GetFirearmModel(int32 Id) const { return WeaponItems.IsValidIndex(Id) ? WeaponItems[Id].Firearm : INDEX_NONE; }
    int32 GetToolbeltWeaponId(int32 Slot) const { return Toolbelt[Slot].WeaponId; }
    const TCHAR* GetInstanceLabel(ESurvivalItem Weapon, int32 Id) const;
    const TCHAR* GetWeaponLabel(ESurvivalItem Weapon) const;
    int32 GetWeaponQuality(int32 WeaponId) const;
    void SelectToolbeltItem(int32 Slot);
    void InspectWeapon(ESurvivalItem Weapon);
    int32 GetActiveHotbarSlot() const { return ActiveHotbarSlot; }
    int32 GetItemCount(ESurvivalItem Item) const;
    bool CanUseItem(ESurvivalItem Item, bool bFromBelt = false) const;
    static ESurvivalItem TrainingBook(ETraining Entry);
    ESurvivalItem GetSelectedInventoryItem() const { return SelectedInventoryItem; }
    void SetSelectedInventoryItem(ESurvivalItem Item)
    {
        SelectedInventoryItem = Item;
        SelectedPackSlot = INDEX_NONE;
        SelectedWeaponId = INDEX_NONE;
    }
    int32 GetSelectedPackSlot() const { return SelectedPackSlot; }
    void SetSelectedPackSlot(int32 Slot);
    static constexpr int32 PackSize = 24;
    static constexpr int32 PackRowWidth = 6;
    static constexpr int32 MaxPackCells = 96;
    int32 GetPackSlotCount() const { return Pack.Num(); }
    FSurvivalPackCell GetPackCell(int32 Slot) const { return Pack.IsValidIndex(Slot) ? Pack[Slot] : FSurvivalPackCell(); }
    ESurvivalItem GetPackItem(int32 Slot) const
    {
        return Pack.IsValidIndex(Slot) && !Pack[Slot].IsEmpty() ? Pack[Slot].Item : ESurvivalItem::None;
    }
    bool MoveMenuItem(bool bFromBelt, int32 From, bool bToBelt, int32 To);
    bool MovePackStack(int32 From, int32 To, bool bHalf);
    bool CanModifyRifle() const;
    bool SwapWeaponPart(int32 PackSlot);
    bool RemoveWeaponPart(int32 PartSlot);
    const FSurvivalWeaponAssembly& GetWeaponAssembly(ESurvivalItem Weapon) const;
    void ChooseHotbarSlot(int32 Slot);
    void UseToolbeltSlot(int32 Slot);
    void UseItem(ESurvivalItem Item, int32 BeltSlot = INDEX_NONE);
    bool CanCraftRecipe(int32 RecipeIndex, int32 Quantity) const;
    float GetWaterIllness() const { return WaterIllness; }
    FString FieldPrompt() const;
    FString StationStatus() const;
    ESurvivalItem StationSlot(int32 Index) const;
    bool CanToggleModule(int32 Index) const;
    void ToggleModule(int32 Index);
    int32 IngredientCost(const FSurvivalRecipe& Recipe, const FSurvivalIngredient& Ingredient, int32 Quantity) const;
    bool CanRecycle() const;
    void Recycle();
    void CraftRecipe(int32 RecipeIndex, int32 Quantity);
    void ToggleInventory();
    const FSurvivalLootSlot* GetContainerSlot(int32 Index) const;
    int32 GetContainerSlotCount() const { return ContainerSlots.Num(); }
    int32 GetContainerRevision() const { return ContainerRevision; }
    bool HasOpenContainer() const { return !ContainerSlots.IsEmpty(); }
    float GetSearchSecondsLeft() const;
    void CloseContainer();
    void TakeContainerLoot(int32 Index = INDEX_NONE, int32 PackTarget = INDEX_NONE);
    int32 CollectHarvest(ESurvivalItem Resource, int32 Offered);
    bool IsViewingPlayerStorage() const { return LootContainer.IsValid() && LootContainer->IsPlayerStorage(); }
    bool DepositContainerLoot(int32 PackSlot, int32 Target, bool bHalf);
    void MoveContainerLoot(int32 From, int32 To, bool bSplit);
    UTextureRenderTarget2D* GetInventoryPortrait() const { return PortraitTexture; }
    void ShowWeaponPortrait(bool bWeapon, bool bCharacter = false);
    void RotateCharacterPortrait(float Degrees);
    bool bCharacterPortrait = false;
    bool CanInspectWeapon(ESurvivalItem Item) const;
    bool HasWeaponMod(ESurvivalItem Weapon, int32 Mod) const;
    bool SupportsAttachment(int32 Mod) const;
    int32 InstalledOnMount(int32 Mount) const;
    bool FitAttachment(int32 PackSlot, int32 Mount = INDEX_NONE);
    bool RemoveAttachment(int32 Mount);
    ESurvivalItem InspectedWeapon = ESurvivalItem::None;
private:
    UPROPERTY(VisibleAnywhere) TObjectPtr<USurvivalAcoustics> Acoustics;
    struct FWeaponInstance
    {
        ESurvivalItem Item;
        FSurvivalWeaponAssembly Assembly;
        int32 Ammo = 0;
        uint64 Mods = 0;
        int32 Firearm = INDEX_NONE;
        ESurvivalItem Load=ESurvivalItem::None;
        bool bLightOn = false;
    };
    TArray<FWeaponInstance> WeaponItems;
    int32 SelectedWeaponId = INDEX_NONE;
    int32 InspectedWeaponId = INDEX_NONE;
    int32 GetWeaponId(ESurvivalItem Weapon) const;
    void CancelWeaponReloadOnSwitch(int32 PreviousWeaponId);
    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> AttachmentMeshes;
    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> AttachmentEmitters;
    TWeakObjectPtr<USceneComponent> InfraredFlood;
    TWeakObjectPtr<USceneComponent> InfraredSpot;
    TWeakObjectPtr<USpotLightComponent> WhiteLamp;
    double NextLampUpdate = 0.;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> InfraredMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CameraSensor;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ScopeSensor;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> AimFocusMaterial;
    bool bTriedInfraredMaterial = false;
    friend class FNightEquipmentControlTest;
    enum class ENightDevice : uint8 { None, Goggles, Binoculars };
    ENightDevice WornNightDevice() const;
    bool bNightVisionOn = false;
    void TogglePersonalLight();
    bool HeldLightOn() const;
    void UpdatePersonalLights();
    void UpdateSensorView(FPostProcessSettings& Settings, TObjectPtr<UMaterialInstanceDynamic>& Sensor,
                          bool bEnabled, bool bPhosphor, const FVector& Eye, bool bBinocularMask = false);
    TWeakObjectPtr<UMeshComponent> LensParent;
    FVector LocalLensCenter = FVector::ZeroVector;
    int32 HeldOptic = INDEX_NONE;
    double LensRadiusCm = 0.;
    FQuat RifleHipRotation = FQuat::Identity;
    FQuat RifleSightRotation = FQuat::Identity;
    bool bAlignIronRotation = false;
    void AlignLens(float Blend, double Relief);
    void UpdateScopeCapture(float Blend, bool bVariable);
    bool bHighOpticZoom = false;
    void RefreshAttachments();
    FTransform AttachmentOffset(int32 Model,int32 Mod) const;
    void ToggleAttachmentFitting();
    void UpdateAttachmentFitting();
    int32 FitModel=INDEX_NONE;
    int32 FitMod=INDEX_NONE;
    TMap<int32,FTransform> FitDraft;
    FString FitStatus;
    void UpdateFirearmModel();
    FVector RifleCameraPose = FVector::ZeroVector;
    struct FRifleClearancePoint
    {
        int32 PartBone;
        FVector PositionInPart;
    };
    TArray<FRifleClearancePoint> RifleClearancePoints;
    void ApplySniperClearance();
    int32 RifleAnimationPhase = INDEX_NONE;
    int32 EquippedFirearm = INDEX_NONE;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> HeldWeaponSurface;
    FVector HeldSurfaceHip = FVector::ZeroVector;
    FVector HeldSurfaceAim = FVector::ZeroVector;
    float RifleADS = 0;
    float ActiveAutomaticInterval() const;
    double RifleShotEndsAt = -1.;
    int32 WeaponCapacity(ESurvivalItem Family) const;
    float WeaponRecoil(ESurvivalItem Weapon) const;
public:
    int32 GearCount(int32 Index) const;
    bool IsWearing(int32 Index) const { return WornGear.ContainsByPredicate([Index](FIntVector Garment){return Garment.X==Index;}); }
    UFUNCTION(Server, Reliable)
    void ServerSetGearEquipped(int32 Index, bool bEquip, int32 Quality, int32 Dye);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    static bool CanQuickSlot(ESurvivalItem Item);
    UFUNCTION(Server,Reliable)
    void ServerCycleDye(int32 Index,int32 Quality,int32 Dye);
    bool SplitSelection();
    bool CanDropSelection() const;
    void DropSelection();
    UFUNCTION(Server, Reliable)
    void ServerDropGear(int32 Index, int32 Quality, int32 Dye);
private:
    UPROPERTY(Replicated)
    TArray<FIntVector> OwnedGear; // Garment definition and quality.
    UPROPERTY(ReplicatedUsing=RefreshGear)
    TArray<FIntVector> WornGear;
    bool HasSpareGarment(FIntVector Garment) const;
    UFUNCTION()
    void RefreshGear();
    UPROPERTY()
    TArray<TObjectPtr<USkeletalMeshComponent>> GearMeshes;
    UPROPERTY()
    TObjectPtr<USceneCaptureComponent2D> PortraitCapture;
    UPROPERTY()
    TObjectPtr<UTextureRenderTarget2D> PortraitTexture;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> InspectionWeapon;
public:
    bool IsInventoryOpen() const { return bInventoryOpen; }
    bool IsDevSpeedActive() const { return bDevSpeedActive; }
    bool IsBuilding() const { return bBuildMode; }
    int32 GetSelectedPiece() const { return GetPlayerBuildPieces()[SelectedPiece]; }
    TOptional<FSurvivalBuildPlacement> FindPlacement() const;
    bool CanFinish(const FSurvivalBuildPlacement& Placement) const;
    const FSurvivalFinishedPiece* FindFinishedPiece() const;
    void TakeSurvivalDamage(int32 Amount, bool bEnemyStrike = false);
    int32 GetFear() const { return FearPercent; }
    void RecordEnemyContact(ASurvivalZombie* Enemy);
    FVector WeaponAimDirection() const;
    bool IsHeadUnderwater() const { return bHeadUnderwater; }
    int32 GetOxygenPercent() const { return OxygenPercent; }
    int32 GetWetnessPercent() const { return WetnessPercent; }
    int32 GetSawCharge() const { return SawPulses; }
    bool IsHungry() const { return Pharmacology.hungry(Vitals.Hunger); }
    float TemporaryWeaponProficiency() const { return Pharmacology.weaponProficiency(); }
    int32 GetHealthPoints() const { return HealthPoints; }
    int32 GetAmmo() const;
    ESurvivalItem ActiveAmmo() const;
    TConstArrayView<ESurvivalItem> GetAmmoWheelItems() const { return WheelItems; }
    int32 GetAmmoWheelSelection() const;
    int32 GetReserveAmmo() const;
    bool IsReloading() const { return ReloadCompleteAt >= 0.0; }
    bool IsAimingSidearm() const;
    bool IsAimingRifle() const;
    float GetScopeBlend() const
    {
        return LensParent.IsValid() && !bThirdPerson && !bBuildMode && !bInventoryOpen && HealthPoints > 0 && (IsRifleSelected() || GetHotbarItem(ActiveHotbarSlot)==ESurvivalItem::Crossbow) ? ScopeBlend : 0.0f;
    }
    bool GetLensAperture(FVector& Center, FVector& Right, FVector& Up) const;
    float GetOpenSightBlend() const;
    bool HasHolographicReticle() const;
    UTextureRenderTarget2D* GetScopeTexture() const;
    bool HasSidearm() const { return bHasSidearm; }
    int32 GetLivingNightHorde() const;
    int32 ThreatPoints() const {return EncounterValue;}
    int32 GetEncounterStage() const;
    int32 RaiderStage() const { return FMath::Clamp(1+(EncounterValue-8)/12,1,7); }
    void ReceiveStrike(int32 Amount, SurvivalInjury::Source Weapon, const FVector& Contact, float Threat=1.f);
    FString InjuryStatus() const;
    bool StartNightHorde(bool bScouts = false);
    void UpdateHordePressure(double Now, bool bNight);
    bool HasHordeWarning() const { return bHordeWarning; }
    void CullDistantHorde();
    bool IsRifleSelected() const { return GetHotbarItem(ActiveHotbarSlot) == ESurvivalItem::Rifle; }
    bool HasRifle() const { return bHasRifle; }
    int32 GetRifleAmmo() const;
    int32 GetRifleReserve() const;
    bool IsRifleReloading() const { return RifleReloadAt >= 0.0; }
    bool ShowHitMarker() const;
    void NotifyFieldHit(bool bHitZombie, bool bBlade);
    void NotifyRoundHit(bool bHitZombie, bool bRifleRound);
    const FSurvivalProgression& GetProgression() const { return Progression; }
    int32 GetLootGameStage() const { return LootGameStage; }
    void BuyTraining(ETraining Entry, int32 TargetRank);

protected:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void OnJumped_Implementation() override;
    virtual void OnMovementModeChanged(EMovementMode Previous, uint8 PreviousCustom) override;
    virtual void Landed(const FHitResult& Hit) override;
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(Replicated) TArray<int32> CarriedBikeParts;
    UPROPERTY(Replicated) TArray<int32> ScooterPouch;
    UPROPERTY(Replicated) float PouchCharge=0;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PowerPreview;
    ESurvivalItem PreviewKit=ESurvivalItem::None;
    FVector PreviewExtent=FVector::ZeroVector;
    FVector PreviewOffset=FVector::ZeroVector;
    FStoredGenerator PendingGenerator;
    void UpdatePowerPreview();
    bool ElectricalPlacement(FHitResult& Hit) const;
    UPROPERTY(Replicated) TObjectPtr<ASurvivalPower> WireStart;
    UFUNCTION(Server,Reliable) void ServerSiphon(ASurvivalSupplyCrate* Car, FVector_NetQuantize10 Point);
    void PlaceElectrical();
    bool PowerInteract(const FHitResult& Hit);
    FString PowerPrompt() const;
    void ReleaseJumpOrBrake();
    UPROPERTY(Replicated) TArray<int32> FleetPouch;
    float DriveThrottle=0.f, DriveTurn=0.f, DriveLift=0.f;
    bool bDriveBrake=false;
    double NextDriveInput=0.;
    float LastRideYaw=0.f;
    UFUNCTION(Server,Unreliable) void ServerDriveVehicle(ASurvivalBicycle* Vehicle,float Throttle,float Turn,float Lift,bool Brake);
    UFUNCTION(Server,Reliable) void ServerPlaceElectrical(FVector_NetQuantize10 Point, uint8 ItemId, FStoredGenerator Generator);
    UFUNCTION(Server,Reliable) void ServerPowerInteract(ASurvivalPower* Device,FVector_NetQuantize10 Point,uint8 Action);
    UFUNCTION() void OnRep_MountedBike();
    UPROPERTY(ReplicatedUsing=OnRep_MountedBike) TObjectPtr<ASurvivalBicycle> MountedBike;
    TWeakObjectPtr<ASurvivalBicycle> TargetBike;
    FVector BikeContact = FVector::ZeroVector;
    double BikePressTime = -1.;
    int32 BikePage = 0;
    int32 BikeRevision = INDEX_NONE;
    TSharedPtr<class SWidget> BikeWidget;
    void BikeTick();
    void ReleaseInteract();
    void OpenBikePage(int32 Page);
    void BikeChoice(int32 Action, int32 Slot = 0);
    bool CanReachBike(const ASurvivalBicycle* Bike, FVector Contact) const;
    UFUNCTION(Server, Reliable)
    void ServerBikeAction(ASurvivalBicycle* Bike, FVector_NetQuantize10 Contact, int32 Action, int32 Slot, int32 Revision, FStoredGenerator Generator);
    const UCameraComponent& GetAimCamera() const;
    bool FindPlanAimHit(double Reach, FHitResult& Hit) const;
    bool FindWorldAimHit(double Reach, FHitResult& Hit) const;
    bool HasReachTo(const FVector& Point, double Reach) const;
    bool HasSupport(const FSurvivalBuildPlacement& Placement) const;
    bool IsFootprintClear(const FSurvivalBuildPlacement& Placement, bool bPlanning) const;

    void UpdateWaterState(float DeltaSeconds);
    void SwimVertical(float Value);
    double NextSplash=0.;
    bool bWaterSwimming = false;
    TWeakObjectPtr<ASurvivalStation> OpenStation;
    ESurvivalItem PendingFieldItem = ESurvivalItem::None;
    bool bFieldRequestPending = false;
    FVector StationContact = FVector::ZeroVector;
    float WaterIllness = 0;
    double NextFieldAction = 0;
    double NextRest = 0;
    TMap<ESurvivalItem, int32> ScrapRemainders;
    TOptional<FSurvivalBuildPlacement> PlacementAt(const FHitResult& Hit, bool bPlan, int32 Piece, int32 Turns, const FVector& Eye) const;
    bool TraceBuildContact(const FVector& Point, double Reach, bool bPlan, FHitResult& Hit) const;
    UFUNCTION(Server, Reliable)
    void ServerQueuePlan(int32 Piece, int32 Turns, bool bPlan, FVector_NetQuantize10 Contact);
    UFUNCTION(Server, Reliable)
    void ServerActOnPlan(ASurvivalBuildChunk* Chunk, int32 Index, FSurvivalBuildPlacement Expected, FVector_NetQuantize10 Contact, bool bFinish);
    bool StationInReach() const;
    bool bOpenedPackForStorage = false;
    bool FieldInteract();
    bool FindFieldHit(FHitResult& Hit) const;
    void DrinkFieldWater(ESurvivalItem Quality);
    void PlaceKit(ESurvivalItem Item);
    void UsePrimitiveTool(ESurvivalItem Item);
    void OpenRegionMap();
    UFUNCTION()
    void RefreshPrimitiveTool();
    UPROPERTY()
    TObjectPtr<USceneComponent> PrimitiveToolRoot;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> PrimitiveHandle;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> PrimitiveHead;
    UPROPERTY(ReplicatedUsing=RefreshPrimitiveTool)
    uint8 VisibleFieldTool = static_cast<uint8>(ESurvivalItem::None);
    uint8 LastRequestedTool = static_cast<uint8>(ESurvivalItem::None);
    UFUNCTION(Server, Reliable)
    void ServerShowFieldTool(uint8 Item);
    UFUNCTION(NetMulticast, Unreliable)
    void MulticastToolSwing(uint8 Item);
    bool bSawHeld = false;
    int32 SawPulses = 0;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> UpperChain;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> LowerChain;
    FVector ChainDirection = FVector::ForwardVector;
    double ToolSwingStart = -10.;
    void HammerUpgrade();
    int32 PendingMaterialCount = 1;
    UFUNCTION(Server, Reliable)
    void ServerUseBuiltPiece(ASurvivalBuildChunk* Chunk, int32 Id, uint8 Action, FVector_NetQuantize10 Point);
    UFUNCTION(Server, Reliable)
    void ServerHammer(ASurvivalBuildChunk* Chunk, int32 Id, int32 Tier, FVector_NetQuantize10 Point);
    friend class ASurvivalWildlife;
    friend class FEquippedHandlingTest;
    void FieldMessage(const FString& Text) const;
    UFUNCTION(Server, Reliable)
    void ServerPlaceKit(uint8 ItemId, FVector_NetQuantize10 Point);
    UFUNCTION(Server, Reliable)
    void ServerChangeModule(ASurvivalStation* Station, uint8 ModuleId, bool bInstall, FVector_NetQuantize10 Point);
    UFUNCTION(Client, Reliable)
    void ClientFieldResult(bool bSuccess, uint8 ReturnId);
    UFUNCTION(Server, Reliable)
    void ServerWearFiber(uint8 ItemId);
    UFUNCTION(Server, Reliable)
    void ServerRecycleGear(int32 Gear, int32 Quality, int32 Dye);
    UFUNCTION(Client, Reliable)
    void ClientGearRecycled(int32 Gear);
    UFUNCTION(Server, Reliable)
    void ServerPrimitiveHit(AActor* Target, FVector_NetQuantize10 Point, uint8 ToolId);
    UFUNCTION(Client, Reliable)
    void ClientGather(int32 Timber, int32 Fiber, int32 Stone);
    double NextServerFieldAction = 0;
    double NextResidentRound = 0.;
    UFUNCTION(Server, Reliable)
    void ServerResidentRound(FVector_NetQuantizeNormal Direction, uint8 Kind, float ArrowSpeed, uint8 AmmoId, int32 Quality);
    UFUNCTION(Server, Reliable)
    void ServerResidentBlade(FVector_NetQuantize10 Contact);
    bool bTouchingWater = false;
    bool bHeadUnderwater = false;
    float OxygenReserve = 100.0f;
    float WetnessLevel = 0.0f;
    double NextRainExposureCheck = 0.;
    float RainWetnessPerSecond = 0.f;
    float DrowningTime = 0.0f;

    UPROPERTY(Replicated)
    uint8 OxygenPercent = 100;
    UPROPERTY(Replicated)
    uint8 WetnessPercent = 0;

    UFUNCTION(Client, Reliable)
    void ClientReceiveSurvivalDamage(int32 Amount);

    void MoveForward(float Value);
    void MoveRight(float Value);
    enum class EStance : uint8 { Standing, Crouched, Prone };
    void StartJump();
    void StartSprint();
    void StopSprint();
    void ToggleDevSpeed();
    void ToggleCrouch();
    void ToggleProne();
    void SetStance(EStance NewStance);
    void UpdateMovementPresentation();
    void Interact();

    UFUNCTION(Server, Reliable)
    void ServerUseRoofLadder(AActor* Ladder, FVector_NetQuantize10 ImpactPoint);
    UFUNCTION(Server, Reliable)
    void ServerToggleWorldDoor(ASurvivalWorldDoor* Door, FVector_NetQuantize10 ImpactPoint);
    UFUNCTION(Server, Reliable)
    void ServerScavenge(ASurvivalSupplyCrate* Crate, FVector_NetQuantize10 ImpactPoint);

    void StoreInventoryLoot(TConstArrayView<FSurvivalLootSlot> Taken, int32 PackTarget, bool bApplyAppraisal);

    UFUNCTION(Client, Reliable)
    void ClientReceiveLoot(const TArray<FSurvivalLootSlot>& Taken, int32 PackTarget, bool bApplyAppraisal);
    UFUNCTION(Client, Reliable)
    void ClientShowContainer(ASurvivalSupplyCrate* Crate, const TArray<FSurvivalLootSlot>& Slots,
        int32 Revision, bool bOpenMenu);
    UFUNCTION(Client, Reliable)
    void ClientSearchTime(float Seconds, bool bFinished);
    UFUNCTION(Server, Reliable)
    void ServerCloseContainer();
    UFUNCTION(Server, Reliable)
    void ServerTakeContainerLoot(ASurvivalSupplyCrate* Crate, int32 Revision,
        const TArray<int32>& Indices, int32 PackTarget);
    UFUNCTION(Server, Reliable)
    void ServerMoveContainerLoot(ASurvivalSupplyCrate* Crate, int32 Revision, int32 From, int32 To, bool bSplit);
    bool CanReachLoot(const ASurvivalSupplyCrate* Crate, FVector ImpactPoint) const;
    bool ValidateContainer(ASurvivalSupplyCrate* Crate, int32 Revision);
    void UpdateContainerSearch(float DeltaSeconds);
    void ShowContainer(ASurvivalSupplyCrate& Crate, bool bOpenMenu);

    struct FSearchProgress { int32 Seed = 0; float SecondsLeft = 0; };
    TMap<FName, FSearchProgress> SearchProgress;
    TWeakObjectPtr<ASurvivalSupplyCrate> SearchingContainer;
    TWeakObjectPtr<ASurvivalSupplyCrate> ServerContainer;
    FVector SearchImpactPoint = FVector::ZeroVector;
    FName ActiveSearchId;
    bool bSearchingContainer = false;
    bool bViewingContainer = false;
    int32 ServerSeenLootRevision = 0;
    double SearchEndsAt = 0;
    TWeakObjectPtr<ASurvivalSupplyCrate> LootContainer;
    TArray<FSurvivalLootSlot> ContainerSlots;
    int32 ContainerRevision = 0;
    TArray<FSurvivalPackCell> PendingLootItems;
    TMap<int32, int32> PendingGearTargets;

    bool HasRoomForExchange(TConstArrayView<FSurvivalIngredient> Ingredients, ESurvivalItem Output, int32 Quantity, bool bBatchCosts = false) const;
    void ChangeItemCount(ESurvivalItem Item, int32 Delta);
    void SetInventoryOpen(bool bOpen);
    void SyncPack();
    int32 FindFreePackCell();
    void AddToPack(ESurvivalItem Item, int32 Amount, int32 Quality);
    void RemoveFromPack(ESurvivalItem Item, int32 Amount);
    void HotbarOne() { ChooseHotbarSlot(0); }
    void HotbarTwo() { ChooseHotbarSlot(1); }
    void HotbarThree() { ChooseHotbarSlot(2); }
    void HotbarFour() { ChooseHotbarSlot(3); }
    void HotbarFive() { ChooseHotbarSlot(4); }
    void HotbarSix() { ChooseHotbarSlot(5); }
    bool IsSidearmSelected() const { return GetHotbarItem(ActiveHotbarSlot) == ESurvivalItem::Sidearm; }
    void UpdateVitals(float DeltaSeconds);
    void UpdateFear(float DeltaSeconds);
    SurvivalFear::FThreat ObserveThreats(double Now) const;
    FRotator WeaponSway() const;
    bool FindWeaponHit(double Reach, FHitResult& Hit) const;
    float FearRecoveryScale() const { return 1.f + .55f * SurvivalFear::Handling(FearPercent); }
    float CurrentStress() const;
    UFUNCTION(Server, Unreliable)
    void ServerReportFearInputs(uint8 Shots, uint8 Targets, uint8 VitalStress, uint8 Fatigue);
    UPROPERTY(Replicated)
    uint8 FearPercent = 0;
    SurvivalFear::FState FearState;
    float FearSampleTime = 0.f;
    double LastEnemyStrike = -100.;
    double LastCrowdSeen = -100.;
    TArray<double> RecentGunshots;
    TMap<TWeakObjectPtr<ASurvivalZombie>, double> RecentEnemyContacts;
    double LastFearReport = -100.;
    uint8 ReportedShots = 0, ReportedTargets = 0, ReportedStress = 0, ReportedFatigue = 0;
    UPROPERTY()
    TObjectPtr<USceneComponent> WeaponSwayRoot;
    UAnimSequence* ChooseReloadPose(UAnimSequence* Normal) const;
    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> ActiveRifleReload;
    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> BowNock;
    double BowNockSeconds = 0.;
    int32 ArrowMaterialSlot = INDEX_NONE;
    bool bShowsArrow = true;
    int32 ShotgunShells = 0;
    int32 ShotgunSeated = 0;
    float RifleReloadRate = 1.f;
    double RifleReloadDuration = 0.;
    void ToggleBuildMode();
    void RotatePiece();
    void FinishReloadGesture();
    void UpdateReloadGesture();
    void CancelReloadGesture();
    bool CanChooseLoad() const;
    bool SetWeaponLoad(ESurvivalItem Item);
    void ReloadHeldFirearm();
    int32 WheelWeaponId = INDEX_NONE;
    int32 QueuedReloadId = INDEX_NONE;
    double WheelOpensAt = 0.;
    TArray<ESurvivalItem> WheelItems;
    TSharedPtr<class FSurvivalWheelMouse> WheelMouse;
    void NextPiece();
    void PreviousPiece();
    void PlacePlan();
    void RemovePlan();
    void Dismantle();
    void ToggleView();
    void UpdateSurvivorAnimation(float DeltaSeconds);
    void RefreshViewmodelGear(USkeletalMeshComponent* Viewmodel);
    float AirborneAnimationTime = 0.0f;
    bool bPlayingRun = false;
    int32 TriggerWeapon = INDEX_NONE;
    int32 BurstRemaining = 0;
    void ReleaseTrigger() { bSawHeld = false; TriggerWeapon = INDEX_NONE; BurstRemaining = 0; }
    void ReleaseAutomatic();
    void PressTrigger();
    void PrimaryAction();
    void EquipSidearm();
    bool FireRound(const FVector& Muzzle, double Range, bool bRifleRound, float ArrowDamage = 0.f, float ArrowSpeed = 0.f);
    void UseFieldWeapon(ESurvivalItem Weapon);
    void ShootFieldArrow(ESurvivalItem Weapon, double Charge);
    void UpdateFieldPresentation(ESurvivalItem Weapon, float DeltaSeconds);
    double FieldDrawFraction() const;
    double FieldDrawAt = -1.;
    double FieldActionAt = -1.;
    double FieldReadyAt = 0.;
    void FireRifle();
    void ReloadRifle();
    void UpdateRifle();
    void LoadRifleViewmodel();
    void UpdateRifleView();
    void UpdateSidearmView();
    void LoadSidearmViewmodel();
    void UpdateSidearmAnimation();
    void UpdateWeaponAim(float DeltaSeconds);
    void UpdateSidearmSightAlignment();
    void PressAim();
    void ReleaseAim();
    void PlaySidearmAnimation(UAnimSequence* Sequence, bool bLoop);
    void StartReload();
    void TestHordeNight();
    void RestartDefense();

    EStance Stance = EStance::Standing;
    bool bSprintHeld = false;
    bool bDevSpeedActive = false;
    float NormalAcceleration = 0.0f;
    double BodyMeshBottom = 0.0;
    FSurvivalMaterials Inventory;
    int32 SelectedPiece = 0;
    int32 QuarterTurns = 0;
    bool bBuildMode = false;
    bool bThirdPerson = false;
    FSurvivalProgression Progression;
    double SurvivalAgeSeconds = 0.0;
    UPROPERTY(Replicated)
    int32 LootGameStage = 1;
    float SprintPracticeTime = 0.0f;
    bool bHasRifle = false;
    double RifleReadyAt = 0.0;
    double RifleReloadAt = -1.0;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> RifleHold;
    UPROPERTY()
    TObjectPtr<UAnimSequence> RifleWalk;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> RifleFire;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> RifleReload;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> CurrentRifleAnimation;

    UPROPERTY(VisibleAnywhere, Category = "Camera")
    TObjectPtr<USkeletalMeshComponent> RifleViewmodel;

    UPROPERTY(VisibleAnywhere, Category = "Weapons")
    TObjectPtr<UStaticMeshComponent> RifleWorldMesh;

    bool bHasSidearm = false;
    FSurvivalItems Items;
    FSurvivalVitals Vitals;
    bool bInventoryOpen = false;
    TArray<FSurvivalPackCell> Pack;
    int32 SelectedPackSlot = INDEX_NONE;
    int32 ActiveHotbarSlot = 0;
    ESurvivalItem SelectedInventoryItem = ESurvivalItem::Food;
    FSurvivalPackCell Toolbelt[HotbarSize];
    float CharacterPortraitYaw = 0.0f;
    double SidearmReloadDuration = 0.;
    int32 PythonReloadRounds = 0;
    int32 PythonInsertsPlayed = 0;
    float PythonReloadRate = 1.f;
    double ReloadCompleteAt = -1.0;
    double NextShotAt = 0.0;
    double SidearmAimedShotAt = -1.0;
    bool bPlayingSidearmLoop = false;
    bool bViewmodelReady = false;
    bool bAimHeld = false;
    float AimBlend = 0.0f;
    float ScopeBlend = 0.0f;
    FVector RifleHip = FVector::ZeroVector;
    FVector RifleAim = FVector::ZeroVector;
    FQuat SidearmHipRotation = FQuat::Identity;
    FQuat SidearmAimRotation = FQuat::Identity;

    UPROPERTY(VisibleAnywhere, Category = "Camera")
    TObjectPtr<USceneCaptureComponent2D> ScopeCapture;

    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> ScopeTexture;
    FVector ViewmodelHip = FVector::ZeroVector;
    FVector ViewmodelAim = FVector::ZeroVector;
    SurvivalInjury::State Injuries;
    SurvivalPharma::State Pharmacology;
    float AnalgesicHealing=0.f;
    ESurvivalItem Consuming=ESurvivalItem::None;
    float UseElapsed=0;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ConsumptionProp;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ConsumptionHand;
    UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> WoundPins;
    UPROPERTY() TObjectPtr<UAnimSequence> ConsumptionClip;
    void BeginConsumption(ESurvivalItem Item);
    void UpdateConsumption(float Dt);
    void UpdateWoundPins();
    void AppendPharmaceuticalStatus(TArray<FString>& Lines) const;
    double FallPeak = 0;
    int32 HealthPoints = SurvivalInjury::MaxHealth;
    double HitMarkerUntil = -1.0;
    double CarriedLootValue() const;
    // The prototype keeps the remote owner's backpack and several XP awards on the owning client.
    UFUNCTION(Server, Unreliable)
    void ServerReportHordeActivity(int32 Level, int64 Experience, int32 CarriedValue);
    int32 EncounterValue=8;
    double NextValueSample=0.;
    int32 ReportedHordeLevel = 1;
    int64 ReportedExperience = 0;
    int32 ReportedCarriedValue = 0;
    double NextHordeReport = 0.;
    int32 HordeLevel() const { return FMath::Max(Progression.CharacterLevel, ReportedHordeLevel); }
    double HordeWealth() const { return IsLocallyControlled() ? CarriedLootValue() : ReportedCarriedValue; }
    FSurvivalHordePressure HordePressure;
    double NextHordeSpawnAttempt = 0.;
    UPROPERTY(Replicated)
    bool bHordeWarning = false;
    UPROPERTY(Replicated)
    int32 NightHordeCount = 0;
    TArray<TWeakObjectPtr<ASurvivalZombie>> HordeScouts;
    TArray<TWeakObjectPtr<ASurvivalZombie>> NightHorde;

    UPROPERTY(Transient)
    TObjectPtr<ASurvivalSidearm> Sidearm;

    UPROPERTY(VisibleAnywhere, Category = "Camera")
    TObjectPtr<USkeletalMeshComponent> SidearmViewmodel;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> ViewmodelIdle;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> ViewmodelWalk;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> ViewmodelFire;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> ViewmodelReload;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> ViewmodelReloadEmpty;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> CurrentViewmodelAnimation;

    UPROPERTY(VisibleAnywhere, Category = "Camera")
    TObjectPtr<UCameraComponent> FirstPersonCamera;

    UPROPERTY(VisibleAnywhere, Category = "Camera")
    TObjectPtr<USpringArmComponent> CameraBoom;

    UPROPERTY(VisibleAnywhere, Category = "Camera")
    TObjectPtr<UCameraComponent> ThirdPersonCamera;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> IdleAnimation;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> WalkAnimation;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> RunAnimation;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> CrouchIdleAnimation;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> CrouchMoveAnimation;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> ProneIdleAnimation;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> ProneMoveAnimation;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> JumpAnimation;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> CurrentAnimation;
};
