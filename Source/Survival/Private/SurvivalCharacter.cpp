#include "SurvivalCharacter.h"
#include "SurvivalReloadPose.h"
#include "SurvivalBodyMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "SurvivalThreat.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "SurvivalBicycle.h"
#include "SurvivalPower.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "SurvivalStation.h"
#include "Algo/Find.h"
#include "SurvivalGear.h"
#include "SurvivalWeaponMods.h"
#include "SurvivalArsenal.h"
#include "InputCoreTypes.h"
#include "Net/UnrealNetwork.h"

#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineGlobals.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Math/RotationMatrix.h"
#include "Sound/SoundBase.h"
#include "SurvivalBuildChunk.h"
#include "SurvivalGameMode.h"
#include "SurvivalWorldState.h"
#include "SurvivalAcoustics.h"
#include "SurvivalLootBudget.h"
#include "SurvivalHUD.h"
#include "SurvivalFieldTools.h"
#include "SurvivalRound.h"
#include "SurvivalSidearm.h"
#include "SurvivalSupplyCrate.h"
#include "SurvivalWorldDoor.h"
#include "SurvivalAccessModule.h"
#include "SurvivalZombie.h"
#include "SurvivalWildlife.h"
#include "SurvivalResident.h"

namespace
{
constexpr double InteractReach = 260.0;
constexpr double BuildReach = 500.0;
constexpr double SupportTolerance = 8.0;
constexpr float WalkSpeed = 600.0f;
constexpr float SprintSpeed = 800.0f;
constexpr float DevWalkSpeed = 10000.0f;
constexpr float CrouchSpeed = 280.0f;
constexpr float ProneSpeed = 120.0f;
constexpr float CrouchHalfHeight = 56.0f;
constexpr float ProneHalfHeight = 34.0f;
constexpr int32 SidearmCapacity = 12;
constexpr double SidearmEyeRelief = 47.0;
UStaticMesh* FirearmWorldMesh(int32 Model)
{
    if (Model < 0 || Model >= UE_ARRAY_COUNT(Arsenal)) return nullptr;
    const TCHAR* AssetName = Model == 0 ? TEXT("Sidearm") : Model == 1 ? TEXT("Sniper") : Arsenal[Model].Asset;
    const TCHAR* Directory = IsFieldWeapon(Arsenal[Model].Family) ? (Arsenal[Model].Family == ESurvivalItem::Knife ? TEXT("FieldHands") : TEXT("NockHands")) : Model >= 4 && Model <= 8 ? TEXT("SightSurface") :
        Model == 3 || Model >= DesertEagleModel ? TEXT("ServiceSurface") :
        (Model == 0 || Model == 2) ? TEXT("OpticSurface") : TEXT("Assembly/Geometry");
    const FString Path = FString::Printf(TEXT("/Game/Art/Crossroads/Arsenal/%s/%s/World.World"), AssetName, Directory);
    return LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn);
}
// Model-space length for sizing inventory and held attachments consistently.
constexpr double FirearmLength[] = {24, 118, 16, 30, 100, 95, 83, 41, 61, 30, 30, 30, 82, 24, 27, 102};
static_assert(UE_ARRAY_COUNT(FirearmLength) == UE_ARRAY_COUNT(Arsenal));

FTransform PlaceWeaponSurface(UStaticMeshComponent* Model, double Length, FRotator Facing, FVector RearPosition)
{
    if (!Model->DoesSocketExist(TEXT("MountMuzzle")))
    {
        const auto Bounds = Model->GetStaticMesh()->GetBounds();
        const bool bAlongY = Bounds.BoxExtent.Y > Bounds.BoxExtent.X;
        const double Scale = Length / FMath::Max(.001, 2.0 * Bounds.BoxExtent.GetMax());
        const FQuat Rotation = Facing.Quaternion() * FRotator(0, bAlongY ? -90 : 0, 0).Quaternion();
        return FTransform(Rotation, RearPosition + Facing.Vector() * (Length * .5)
            - Rotation.RotateVector(Bounds.Origin * Scale), FVector(Scale));
    }
    const FTransform Rear = Model->GetSocketTransform(TEXT("MountRear"), RTS_Component);
    const FVector Muzzle = Model->GetSocketTransform(TEXT("MountMuzzle"), RTS_Component).GetLocation();
    const double Scale = Length / FMath::Max(.001, FVector::Dist(Rear.GetLocation(), Muzzle));
    const FQuat Rotation = Facing.Quaternion() * Rear.GetRotation().Inverse();
    return FTransform(Rotation, RearPosition - Rotation.RotateVector(Rear.GetLocation() * Scale), FVector(Scale));
}
const FName SniperMuzzle(TEXT("ViewMuzzle"));
const FName ViewmodelGripBone(TEXT("PBody_058"));
}

ASurvivalCharacter::ASurvivalCharacter(const FObjectInitializer& Initializer)
    : Super(Initializer.SetDefaultSubobjectClass<USurvivalBodyMesh>(ACharacter::MeshComponentName))
{
    FleetPouch.Init(0,4*ASurvivalBicycle::PartCount);
    ScooterPouch.Init(0, ASurvivalBicycle::PartCount);
    CarriedBikeParts.Init(0, ASurvivalBicycle::PartCount);
    Pack.SetNum(PackSize);
    PrimaryActorTick.bCanEverTick = true;
    bReplicates = true;
    SetReplicateMovement(true);
    bUseControllerRotationYaw = true;
    GetCapsuleComponent()->InitCapsuleSize(ProneHalfHeight, 88.0f);
    GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
    GetCharacterMovement()->SetCrouchedHalfHeight(CrouchHalfHeight);
    GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
    GetCharacterMovement()->MaxWalkSpeedCrouched = CrouchSpeed;

    Acoustics = CreateDefaultSubobject<USurvivalAcoustics>(TEXT("Acoustics"));
    FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
    FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
    FirstPersonCamera->SetRelativeLocation(FVector(0.0, 0.0, BaseEyeHeight));
    FirstPersonCamera->bUsePawnControlRotation = true;

    WeaponSwayRoot = CreateDefaultSubobject<USceneComponent>(TEXT("WeaponSway"));
    WeaponSwayRoot->SetupAttachment(FirstPersonCamera);
    ConsumptionProp=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Consumable"));
    ConsumptionProp->SetupAttachment(FirstPersonCamera);
    ConsumptionHand=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ConsumptionHand"));
    ConsumptionHand->SetupAttachment(ConsumptionProp);
    for (auto* Part : {ConsumptionProp.Get(),ConsumptionHand.Get()})
    {
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCastShadow(false);
        Part->SetVisibility(false);
    }
    PrimitiveToolRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PrimitiveToolPose"));
    PrimitiveToolRoot->SetupAttachment(WeaponSwayRoot);
    PrimitiveHandle = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FieldToolHandle"));
    PrimitiveHead = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FieldToolHead"));
    for (auto* ToolPart : {PrimitiveHandle.Get(), PrimitiveHead.Get()})
    {
        ToolPart->SetupAttachment(PrimitiveToolRoot);
        ToolPart->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        ToolPart->SetOnlyOwnerSee(true);
        ToolPart->SetHiddenInGame(true);
        ToolPart->SetVisibility(false);
        ToolPart->SetCanEverAffectNavigation(false);
    }

    UpperChain = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("UpperChain"));
    LowerChain = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LowerChain"));
    for (auto* Row : {UpperChain.Get(), LowerChain.Get()})
    {
        Row->SetupAttachment(PrimitiveHandle);
        Row->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Row->SetCanEverAffectNavigation(false);
        Row->SetVisibility(false);
    }

    SidearmViewmodel = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SidearmViewmodel"));
    SidearmViewmodel->SetupAttachment(WeaponSwayRoot);
    SidearmViewmodel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SidearmViewmodel->SetCastShadow(false);
    SidearmViewmodel->SetOnlyOwnerSee(true);
    SidearmViewmodel->SetHiddenInGame(true);
    SidearmViewmodel->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

    ScopeCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("ScopeCapture"));
    ScopeCapture->SetupAttachment(FirstPersonCamera);
    ScopeCapture->SetAbsolute(false, true, false);
    ScopeCapture->bCaptureEveryFrame = false;
    ScopeCapture->bCaptureOnMovement = false;
    ScopeCapture->bAlwaysPersistRenderingState = true;
    ScopeCapture->CaptureSource = SCS_FinalColorLDR;
    ScopeCapture->FOVAngle = 20.0f;

    RifleViewmodel = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("RifleViewmodel"));
    RifleViewmodel->SetupAttachment(WeaponSwayRoot);
    RifleViewmodel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RifleViewmodel->SetCastShadow(false);
    RifleViewmodel->SetOnlyOwnerSee(true);
    RifleViewmodel->SetHiddenInGame(true);
    RifleViewmodel->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

    HeldWeaponSurface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeldWeaponSurface"));
    HeldWeaponSurface->SetupAttachment(WeaponSwayRoot);
    HeldWeaponSurface->SetOnlyOwnerSee(true);
    HeldWeaponSurface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HeldWeaponSurface->SetCastShadow(false);
    HeldWeaponSurface->SetHiddenInGame(true);

    RifleWorldMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RifleWorldMesh"));
    RifleWorldMesh->SetupAttachment(GetMesh());
    RifleWorldMesh->SetRelativeRotation(FRotator(0, 0, 90));
    RifleWorldMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RifleWorldMesh->SetHiddenInGame(true);

    CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    CameraBoom->SetupAttachment(GetCapsuleComponent());
    CameraBoom->SetRelativeLocation(FVector(0, 0, BaseEyeHeight));
    CameraBoom->TargetArmLength = 300.0;
    CameraBoom->SocketOffset = FVector(0, 55, 10);
    CameraBoom->bUsePawnControlRotation = true;

    ThirdPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ThirdPersonCamera"));
    ThirdPersonCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
    ThirdPersonCamera->SetAutoActivate(false);

    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetMesh()->SetOwnerNoSee(true);
    PortraitCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("EquipmentPortrait"));
    PortraitCapture->SetupAttachment(GetRootComponent());
    PortraitCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    PortraitCapture->CaptureSource = SCS_FinalColorLDR;
    PortraitCapture->ShowFlags.SetLighting(false);
    PortraitCapture->bCaptureEveryFrame = false;
    PortraitCapture->bCaptureOnMovement = false;
    InspectionWeapon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InspectionWeapon"));
    InspectionWeapon->SetupAttachment(GetRootComponent());
    InspectionWeapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    InspectionWeapon->SetVisibleInSceneCaptureOnly(true);
    InspectionWeapon->SetVisibility(false);
}

void ASurvivalCharacter::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() != NM_DedicatedServer)
    {
        if (auto* Focus = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Art/Crossroads/Arsenal/M_AimFocus.M_AimFocus")))
            AimFocusMaterial = UMaterialInstanceDynamic::Create(Focus, this);
    }
    RifleViewmodel->AddTickPrerequisiteActor(this);
    SidearmViewmodel->AddTickPrerequisiteActor(this);
    GetMesh()->AddTickPrerequisiteComponent(RifleViewmodel);
    GetMesh()->AddTickPrerequisiteComponent(SidearmViewmodel);
    RifleViewmodel->RegisterOnBoneTransformsFinalizedDelegate(
        FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &ASurvivalCharacter::ApplySniperClearance));
    USkeletalMesh* SurvivorMesh = LoadObject<USkeletalMesh>(nullptr,
        TEXT("/Game/Art/Crossroads/Player/SK_Survivor.SK_Survivor"));
    if (!SurvivorMesh)
    {
        return;
    }

    USkeletalMeshComponent* Body = GetMesh();
    Body->SetSkeletalMesh(SurvivorMesh);
    const FName RightHand(TEXT("RightHand"));
    if (Body->DoesSocketExist(RightHand))
    {
        RifleWorldMesh->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, RightHand);
    }
    // The equipment portrait and follower meshes also need the owner's current bone transforms.
    Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    const FBoxSphereBounds Bounds = SurvivorMesh->GetBounds();
    const double Scale = 175.0 / FMath::Max(1.0, 2.0 * Bounds.BoxExtent.Z);
    BodyMeshBottom = (Bounds.Origin.Z - Bounds.BoxExtent.Z) * Scale;
    Body->SetRelativeScale3D(FVector(Scale));
    Body->SetRelativeRotation(FRotator(0, -90, 0));
    UpdateMovementPresentation();

    const auto LoadClip = [](const TCHAR* Name)
    {
        const FString Path = FString::Printf(TEXT("/Game/Art/Crossroads/Player/%s.%s"), Name, Name);
        return LoadObject<UAnimSequence>(nullptr, *Path);
    };
    IdleAnimation = LoadClip(TEXT("SurvivorIdle"));
    WalkAnimation = LoadClip(TEXT("SurvivorWalk"));
    RunAnimation = LoadClip(TEXT("SurvivorRun"));
    JumpAnimation = LoadClip(TEXT("SurvivorJump"));
    CrouchIdleAnimation = LoadClip(TEXT("SurvivorCrouchIdle"));
    CrouchMoveAnimation = LoadClip(TEXT("SurvivorCrouchMove"));
    ProneIdleAnimation = LoadClip(TEXT("SurvivorProneIdle"));
    ProneMoveAnimation = LoadClip(TEXT("SurvivorProneMove"));
    UpdateSurvivorAnimation(0.0f);
}

void ASurvivalCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GetCharacterMovement()->IsFalling()) FallPeak=FMath::Max(FallPeak,GetActorLocation().Z);
#if WITH_EDITOR
    UpdateAttachmentFitting();
#endif
    BikeTick();
    if (IsLocallyControlled()) UpdatePowerPreview();
    UpdateReloadGesture();
    if (IsLocallyControlled())
    {
        const bool Rifle = IsRifleSelected() && IsRifleReloading();
        const bool Pistol = IsSidearmSelected() && IsReloading();
        const double Duration = Rifle ? RifleReloadDuration : SidearmReloadDuration;
        const double End = Rifle ? RifleReloadAt : ReloadCompleteAt;
        const float Progress = (Rifle || Pistol) && Duration > 0.
            ? FMath::Clamp(1. - (End - GetWorld()->GetTimeSeconds()) / Duration, 0., 1.) : -1.f;
        const bool MagazineTrack = Rifle && EquippedFirearm >= 0 && EquippedFirearm < UE_ARRAY_COUNT(Arsenal)
            && FCString::Strcmp(Arsenal[EquippedFirearm].Asset, TEXT("AK12")) == 0;
        Acoustics->Reload(Rifle && ShotgunShells ? -1.f : Progress, Duration, Rifle, MagazineTrack);
    }
    if (!HasAuthority() && IsLocallyControlled() && GetWorld()->GetTimeSeconds() >= NextHordeReport)
    {
        NextHordeReport = GetWorld()->GetTimeSeconds() + 5.;
        ServerReportHordeActivity(Progression.CharacterLevel, Progression.EarnedExperience,
            static_cast<int32>(FMath::Min(10000000., CarriedLootValue())));
    }
    if (HasAuthority() && HealthPoints > 0)
    {
        SurvivalAgeSeconds += DeltaSeconds;
        const auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
        const float DayLength = Mode ? Mode->GetDayLengthSeconds() : SurvivalClimate::DaySeconds;
        const int32 DaysSurvived = FMath::FloorToInt32(SurvivalAgeSeconds / DayLength);
        const double Now=GetWorld()->GetTimeSeconds();
        if (Now>=NextValueSample)
        {
            NextValueSample=Now+1.;
            int32 Learned=0;
            for (int32 I=0; I<FSurvivalProgression::EntryCount; ++I)
            {
                const auto Skill=static_cast<ETraining>(I);
                Learned+=FMath::Max(0,Progression.Rank(Skill)-GetTrainingInfo(Skill).InitialRank);
            }
            EncounterValue=SurvivalThreat::PlayerValue(HordeLevel(),Learned,HordeWealth());
            LootGameStage=SurvivalLootBudget::GetGameStage(Progression.CharacterLevel,DaysSurvived)+(EncounterValue-8)/8;
        }
    }
    if (HasAuthority() && (bSearchingContainer || bViewingContainer))
        UpdateContainerSearch(DeltaSeconds);
    if (bSawHeld)
    {
        if (GetHotbarItem(ActiveHotbarSlot) != ESurvivalItem::Chainsaw || HealthPoints <= 0 ||
            bBuildMode || bInventoryOpen || HasOpenContainer() || MountedBike)
            bSawHeld = false;
        else
            UsePrimitiveTool(ESurvivalItem::Chainsaw);
    }
    if (TriggerWeapon != INDEX_NONE)
    {
        const bool bRifle = IsRifleSelected();
        const bool bBlocked = Toolbelt[ActiveHotbarSlot].WeaponId != TriggerWeapon ||
            (!bRifle && !IsSidearmSelected()) || HealthPoints <= 0 || bBuildMode || bInventoryOpen || HasOpenContainer() ||
            (bRifle ? IsRifleReloading() || GetRifleAmmo() <= 0 : IsReloading() || GetAmmo() <= 0);
        if (bBlocked) ReleaseTrigger();
        else if (GetWorld()->GetTimeSeconds() >= (bRifle ? RifleReadyAt : NextShotAt))
        {
            const int32 Before = bRifle ? GetRifleAmmo() : GetAmmo();
            PrimaryAction();
            if ((bRifle ? GetRifleAmmo() : GetAmmo()) == Before || (BurstRemaining > 0 && --BurstRemaining == 0))
                ReleaseTrigger();
        }
    }
    if (HealthPoints > 0 && (HasAuthority() || IsLocallyControlled()))
        UpdateWaterState(DeltaSeconds);
    if (PrimitiveHandle->IsVisible())
    {
        const auto Held = IsLocallyControlled() ? GetHotbarItem(ActiveHotbarSlot) : static_cast<ESurvivalItem>(VisibleFieldTool);
        const bool Modern = IsModernTool(Held);
        const double Duration = Modern ? FieldTool(Held).Interval : .35;
        const double Phase = FMath::Clamp((GetWorld()->GetTimeSeconds() - ToolSwingStart) / Duration, 0., 1.);
        const double Stroke = Held == ESurvivalItem::Chainsaw ? FMath::Sin(6.*PI*Phase) * FMath::Sin(PI*Phase) :
            FMath::Sin(PI*Phase) * (Modern ? -FMath::Cos(PI*Phase)*2. : 1.);
        const FRotator Arc = Modern ? FieldTool(Held).Stroke : FRotator(32,0,0);
        const bool Carry=Held==ESurvivalItem::SolarKit || Held==ESurvivalItem::GeneratorKit;
        const FRotator Rest = Carry || Held == ESurvivalItem::Chainsaw ? FRotator::ZeroRotator : FRotator(-28,0,-12);
        PrimitiveToolRoot->SetRelativeRotation(Rest + Arc * Stroke);
        if (Held == ESurvivalItem::Chainsaw)
        {
            // Each row moves one tooth pitch per cycle, in opposite directions.
            const double Travel = Phase < 1. ? 1.7 * FMath::Frac(Phase*4.) : 0.;
            UpperChain->SetRelativeLocation(ChainDirection*Travel);
            LowerChain->SetRelativeLocation(-ChainDirection*Travel);
        }
    }
    UpdateVitals(DeltaSeconds);
    UpdateConsumption(DeltaSeconds);
    if (bCharacterPortrait) UpdateWoundPins();
    UpdateFear(DeltaSeconds);
    if (IsLocallyControlled())
    {
        if (ThirdPersonWeaponRig()) WeaponSwayRoot->SetWorldRotation(GetControlRotation().Quaternion()*WeaponSway().Quaternion());
        else WeaponSwayRoot->SetRelativeRotation(WeaponSway());
    }
    UpdateRifle();
    UpdateSurvivorAnimation(DeltaSeconds);
    if (bHasSidearm && HealthPoints > 0)
    {
        UpdateSidearmAnimation();
    }
    UpdateWeaponAim(DeltaSeconds);
    if (IsLocallyControlled()) UpdatePersonalLights();
    SyncPack();
}

void ASurvivalCharacter::UpdateSurvivorAnimation(float DeltaSeconds)
{
    if (Consuming!=ESurvivalItem::None && ConsumptionClip) return;
    const FVector Velocity = GetVelocity();
    const double SpeedSquared = Velocity.SizeSquared2D();
    const bool bMoving = SpeedSquared > FMath::Square(20.0);
    const UCharacterMovementComponent* Movement = GetCharacterMovement();
    const bool bAirborne = Movement->IsFalling();
    AirborneAnimationTime = bAirborne ? AirborneAnimationTime + DeltaSeconds : 0.0f;
    // Jump immediately on takeoff, but ignore brief floor gaps while running.
    const bool bShowJump = bAirborne && (Velocity.Z > 80.0 || AirborneAnimationTime > 0.10f
        || (JumpAnimation && CurrentAnimation == JumpAnimation));
    UAnimSequence* Desired = IdleAnimation.Get();
    if (MountedBike) Desired = CrouchIdleAnimation.Get();
    else if (Stance == EStance::Prone)
    {
        Desired = bMoving ? ProneMoveAnimation.Get() : ProneIdleAnimation.Get();
    }
    else if (bIsCrouched)
    {
        Desired = bMoving ? CrouchMoveAnimation.Get() : CrouchIdleAnimation.Get();
    }
    else if (bShowJump && JumpAnimation)
    {
        Desired = JumpAnimation.Get();
    }
    else if (bMoving)
    {
        // The local player already knows the sprint cap. Remote movement uses
        // two speed thresholds so floor and replication jitter won't restart the clip.
        const bool bLocalSprint = IsLocallyControlled() && Movement->MaxWalkSpeed >= SprintSpeed;
        const float RunEntrySpeed = bLocalSprint ? WalkSpeed * 0.8f : WalkSpeed + 45.0f;
        const float RunExitSpeed = bLocalSprint ? WalkSpeed * 0.65f : WalkSpeed + 10.0f;
        bPlayingRun = SpeedSquared > FMath::Square(bPlayingRun ? RunExitSpeed : RunEntrySpeed);
        Desired = bPlayingRun && RunAnimation ? RunAnimation.Get() : WalkAnimation.Get();
    }
    else
    {
        bPlayingRun = false;
    }
    if (Desired && Desired != CurrentAnimation.Get())
    {
        CurrentAnimation = Desired;
        GetMesh()->PlayAnimation(Desired, Desired != JumpAnimation.Get());
    }
}

void ASurvivalCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    PlayerInputComponent->BindAction(TEXT("PersonalLight"),IE_Pressed,this,&ASurvivalCharacter::TogglePersonalLight);
    PlayerInputComponent->BindAxis(TEXT("SwimVertical"), this, &ASurvivalCharacter::SwimVertical);
#if WITH_EDITOR
    PlayerInputComponent->BindKey(EKeys::F7, IE_Pressed, this, &ASurvivalCharacter::ToggleAttachmentFitting);
#endif
    PlayerInputComponent->BindAxis(TEXT("MoveForward"), this, &ASurvivalCharacter::MoveForward);
    PlayerInputComponent->BindAxis(TEXT("MoveRight"), this, &ASurvivalCharacter::MoveRight);
    PlayerInputComponent->BindAxis(TEXT("Turn"), this, &APawn::AddControllerYawInput);
    PlayerInputComponent->BindAxis(TEXT("LookUp"), this, &APawn::AddControllerPitchInput);
    PlayerInputComponent->BindAction(TEXT("Jump"), IE_Pressed, this, &ASurvivalCharacter::StartJump);
    PlayerInputComponent->BindAction(TEXT("Jump"), IE_Released, this, &ASurvivalCharacter::ReleaseJumpOrBrake);
    PlayerInputComponent->BindAction(TEXT("PlaceElectrical"),IE_Pressed,this,&ASurvivalCharacter::PlaceElectrical);
    PlayerInputComponent->BindAction(TEXT("Sprint"), IE_Pressed, this, &ASurvivalCharacter::StartSprint);
    PlayerInputComponent->BindAction(TEXT("Sprint"), IE_Released, this, &ASurvivalCharacter::StopSprint);
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
    PlayerInputComponent->BindAction(TEXT("ToggleDevSpeed"), IE_Pressed, this, &ASurvivalCharacter::ToggleDevSpeed);
#endif
    PlayerInputComponent->BindAction(TEXT("Crouch"), IE_Pressed, this, &ASurvivalCharacter::ToggleCrouch);
    PlayerInputComponent->BindAction(TEXT("Prone"), IE_Pressed, this, &ASurvivalCharacter::ToggleProne);
    PlayerInputComponent->BindAction(TEXT("Interact"), IE_Pressed, this, &ASurvivalCharacter::Interact);
    PlayerInputComponent->BindAction(TEXT("Interact"), IE_Released, this, &ASurvivalCharacter::ReleaseInteract);
    PlayerInputComponent->BindAction(TEXT("CloseLoot"), IE_Pressed, this, &ASurvivalCharacter::CloseContainer);
    PlayerInputComponent->BindAction(TEXT("RegionMap"), IE_Pressed, this, &ASurvivalCharacter::OpenRegionMap);
    PlayerInputComponent->BindAction(TEXT("Inventory"), IE_Pressed, this, &ASurvivalCharacter::ToggleInventory);
    PlayerInputComponent->BindAction(TEXT("HotbarOne"), IE_Pressed, this, &ASurvivalCharacter::HotbarOne);
    PlayerInputComponent->BindAction(TEXT("HotbarTwo"), IE_Pressed, this, &ASurvivalCharacter::HotbarTwo);
    PlayerInputComponent->BindAction(TEXT("HotbarThree"), IE_Pressed, this, &ASurvivalCharacter::HotbarThree);
    PlayerInputComponent->BindAction(TEXT("HotbarFour"), IE_Pressed, this, &ASurvivalCharacter::HotbarFour);
    PlayerInputComponent->BindAction(TEXT("HotbarFive"), IE_Pressed, this, &ASurvivalCharacter::HotbarFive);
    PlayerInputComponent->BindAction(TEXT("HotbarSix"), IE_Pressed, this, &ASurvivalCharacter::HotbarSix);
    PlayerInputComponent->BindAction(TEXT("ToggleBuildMode"), IE_Pressed, this, &ASurvivalCharacter::ToggleBuildMode);
    PlayerInputComponent->BindAction(TEXT("RotatePiece"), IE_Pressed, this, &ASurvivalCharacter::RotatePiece);
    PlayerInputComponent->BindAction(TEXT("RotatePiece"), IE_Released, this, &ASurvivalCharacter::FinishReloadGesture);
    PlayerInputComponent->BindAction(TEXT("NextPiece"), IE_Pressed, this, &ASurvivalCharacter::NextPiece);
    PlayerInputComponent->BindAction(TEXT("PreviousPiece"), IE_Pressed, this, &ASurvivalCharacter::PreviousPiece);
    PlayerInputComponent->BindAction(TEXT("AimWeapon"), IE_Pressed, this, &ASurvivalCharacter::PressAim);
    PlayerInputComponent->BindAction(TEXT("AimWeapon"), IE_Released, this, &ASurvivalCharacter::ReleaseAim);
    PlayerInputComponent->BindAction(TEXT("PrimaryAction"), IE_Pressed, this, &ASurvivalCharacter::PressTrigger);
    PlayerInputComponent->BindAction(TEXT("PrimaryAction"), IE_Released, this, &ASurvivalCharacter::ReleaseAutomatic);
    PlayerInputComponent->BindAction(TEXT("RemovePlan"), IE_Pressed, this, &ASurvivalCharacter::RemovePlan);
    PlayerInputComponent->BindAction(TEXT("Dismantle"), IE_Pressed, this, &ASurvivalCharacter::Dismantle);
    PlayerInputComponent->BindAction(TEXT("ToggleView"), IE_Pressed, this, &ASurvivalCharacter::ToggleView);
    PlayerInputComponent->BindAction(TEXT("TestHordeNight"), IE_Pressed, this, &ASurvivalCharacter::TestHordeNight);
    PlayerInputComponent->BindAction(TEXT("RestartDefense"), IE_Pressed, this, &ASurvivalCharacter::RestartDefense);
}

void ASurvivalCharacter::UpdateWaterState(float DeltaSeconds)
{
    const FVector Center = GetActorLocation();
    const double HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const double Feet = Center.Z - HalfHeight;
    TArray<FHitResult> Hits;
    if (!ActorHasTag(TEXT("CrossroadsMetroPassenger")))
    {
        GetWorld()->LineTraceMultiByChannel(Hits, Center + FVector(0, 0, 10000), FVector(Center.X, Center.Y, Feet),
            ECC_GameTraceChannel3, FCollisionQueryParams(SCENE_QUERY_STAT(WaterSurface), false, this));
    }
    double Depth = 0.;
    FVector Flow = FVector::ZeroVector;
    for (const auto& Hit : Hits)
    {
        if (const auto* Body = Cast<AWaterBody>(Hit.GetActor()))
        {
            FVector Surface, Normal, Velocity;
            float BedDepth = 0.f;
            const UWaterBodyComponent* Water = Body->GetWaterBodyComponent();
            if (Water && Water->GetWaterSurfaceInfoAtLocation(Center, Surface, Normal, Velocity, BedDepth, false)
                && Surface.Z - Feet > Depth)
            {
                Depth = Surface.Z - Feet;
                Flow = Velocity;
            }
        }
        else if (Hit.GetComponent() && Hit.GetComponent()->GetCollisionProfileName() == TEXT("CrossroadsWater"))
        {
            // Saved regions created before the Water plugin migration.
            Depth = FMath::Max(Depth, Hit.ImpactPoint.Z - Feet);
        }
    }
    const bool bInWater = Depth > 0.;
    if (IsLocallyControlled() && bInWater!=bTouchingWater && GetWorld()->GetTimeSeconds()>=NextSplash)
    {
        Acoustics->Action(ESurvivalSound::Splash);
        NextSplash=GetWorld()->GetTimeSeconds()+.55;
    }
    if (bWaterSwimming && IsLocallyControlled() && GetVelocity().SizeSquared()>FMath::Square(45.) && GetWorld()->GetTimeSeconds()>=NextSplash)
    {
        Acoustics->Action(ESurvivalSound::Swim);
        NextSplash=GetWorld()->GetTimeSeconds()+.95;
    }
    bTouchingWater = bInWater;
    bHeadUnderwater = Depth > HalfHeight * 2;
    // A lower exit threshold lets the swimmer hold their head above the surface.
    const bool bShouldSwim = Depth > HalfHeight * (bWaterSwimming ? .85 : 1.35);
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    if (!MountedBike && bShouldSwim && Movement->MovementMode != MOVE_Flying)
    {
        Movement->MaxFlySpeed = 225.0f;
        Movement->BrakingDecelerationFlying = 520.0f;
        Movement->SetMovementMode(MOVE_Flying);
    }
    else if (!bShouldSwim && bWaterSwimming && Movement->MovementMode == MOVE_Flying)
    {
        Movement->SetMovementMode(MOVE_Falling);
    }
    if (!MountedBike && bShouldSwim)
    {
        // A weak current carries an idle swimmer, while input can still overcome it.
        const FVector Current = FVector(Flow.X, Flow.Y, 0.).GetClampedToMaxSize(80.);
        Movement->AddForce(Current * Movement->Mass);
        // Ease an idle swimmer toward a breathable waterline. Dive input can overcome buoyancy.
        const float Buoyancy = FMath::Clamp(float(Depth / HalfHeight - 1.64), 0.0f, 1.0f);
        Movement->AddForce(FVector::UpVector * (Movement->Mass * 95.0f * Buoyancy));
    }
    bWaterSwimming = bShouldSwim;
    if (!HasAuthority()) return;

    if (const double Now = GetWorld()->GetTimeSeconds(); Now >= NextRainExposureCheck)
    {
        NextRainExposureCheck = Now + .5;
        RainWetnessPerSecond = 0.f;
        if (const auto* State = GetWorld()->GetGameState<ASurvivalWorldState>())
        {
            const double Rain = State->WeatherAt(Center).Rain;
            if (Rain > .03 && !GetWorld()->LineTraceTestByChannel(Center, Center + FVector(0, 0, 3000.),
                ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(RainCover), false, this)))
                RainWetnessPerSecond = static_cast<float>(5. * Rain);
        }
    }
    const float WetnessRate = bInWater ? (bShouldSwim ? 60.f : 12.f) : RainWetnessPerSecond - 1.f;
    WetnessLevel = FMath::Clamp(WetnessLevel + DeltaSeconds * WetnessRate, 0.f, 100.f);
    const float AirSecondsLeft = OxygenReserve / 2.5f;
    OxygenReserve = FMath::Clamp(OxygenReserve +
        DeltaSeconds * (bHeadUnderwater ? -2.5f : 12.5f), 0.0f, 100.0f);
    WetnessPercent = FMath::CeilToInt(WetnessLevel);
    OxygenPercent = FMath::CeilToInt(OxygenReserve);
    if (bHeadUnderwater && OxygenReserve <= 0)
    {
        DrowningTime += FMath::Max(0.0f, DeltaSeconds - AirSecondsLeft);
        const int32 Seconds = FMath::FloorToInt(DrowningTime);
        if (Seconds > 0)
        {
            DrowningTime -= Seconds;
            const int32 Damage = Seconds * 5;
            TakeSurvivalDamage(Damage);
            if (!IsLocallyControlled()) ClientReceiveSurvivalDamage(Damage);
        }
    }
    else
    {
        DrowningTime = 0;
    }
}

void ASurvivalCharacter::ClientReceiveSurvivalDamage_Implementation(int32 Amount)
{
    if (!HasAuthority()) TakeSurvivalDamage(Amount);
}

void ASurvivalCharacter::SwimVertical(float Value)
{
    if (MountedBike) { DriveLift=Value; return; }
    if (bWaterSwimming && !bInventoryOpen) AddMovementInput(FVector::UpVector, Value);
}

void ASurvivalCharacter::MoveForward(float Value)
{
    if (MountedBike) { DriveThrottle=Value; return; }
    AddMovementInput(bWaterSwimming ? GetControlRotation().Vector() : GetActorForwardVector(), Value);
}

void ASurvivalCharacter::MoveRight(float Value)
{
    if (MountedBike) DriveTurn=Value;
    else AddMovementInput(GetActorRightVector(), Value);
}

void ASurvivalCharacter::OnJumped_Implementation()
{
    Super::OnJumped_Implementation();
    if (IsLocallyControlled()) Acoustics->Action(ESurvivalSound::Cloth);
}

void ASurvivalCharacter::OnMovementModeChanged(EMovementMode Previous, uint8 PreviousCustom)
{
    Super::OnMovementModeChanged(Previous,PreviousCustom);
    if (GetCharacterMovement()->IsFalling()) FallPeak=GetActorLocation().Z;
}

void ASurvivalCharacter::Landed(const FHitResult& Hit)
{
    if (HasAuthority() && GetCharacterMovement()->IsFalling() && !MountedBike && !bWaterSwimming && HealthPoints>0)
    {
        const int32 Damage=SurvivalInjury::FallDamage(FallPeak-GetActorLocation().Z);
        if (Damage>0)
        {
            if (Damage<HealthPoints) Injuries.land(Damage,FMath::FRand(),FMath::FRand(),FMath::RandBool());
            TakeSurvivalDamage(Damage);
            if (!IsLocallyControlled()) ClientReceiveSurvivalDamage(Damage);
        }
    }
    Super::Landed(Hit);
    if (IsLocallyControlled())
        Acoustics->Landing(Hit);
}

void ASurvivalCharacter::StartJump()
{
    if (MountedBike) { bDriveBrake=!MountedBike->IsAircraft(); return; }
    if (!bWaterSwimming && !bIsCrouched && !bInventoryOpen)
    {
        Jump();
    }
}

void ASurvivalCharacter::StartSprint()
{
    bSprintHeld = true;
}

void ASurvivalCharacter::StopSprint()
{
    bSprintHeld = false;
}

void ASurvivalCharacter::ToggleDevSpeed()
{
    if (HealthPoints <= 0 || bInventoryOpen)
    {
        return;
    }

    UCharacterMovementComponent* Movement = GetCharacterMovement();
    if (!bDevSpeedActive)
    {
        NormalAcceleration = Movement->MaxAcceleration;
        Movement->MaxAcceleration = DevWalkSpeed * 2.0f;
    }
    else
    {
        Movement->MaxAcceleration = NormalAcceleration;
        const FVector Horizontal = FVector(Movement->Velocity.X, Movement->Velocity.Y, 0.0)
            .GetClampedToMaxSize(WalkSpeed);
        Movement->Velocity.X = Horizontal.X;
        Movement->Velocity.Y = Horizontal.Y;
    }
    bDevSpeedActive = !bDevSpeedActive;
}

void ASurvivalCharacter::ToggleCrouch()
{
    if (MountedBike) return;
    SetStance(Stance == EStance::Crouched ? EStance::Standing : EStance::Crouched);
}

void ASurvivalCharacter::ToggleProne()
{
    if (MountedBike) return;
    SetStance(Stance == EStance::Prone ? EStance::Standing : EStance::Prone);
}

void ASurvivalCharacter::SetStance(EStance NewStance)
{
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    if (HealthPoints <= 0 || bInventoryOpen || !Movement->IsMovingOnGround())
    {
        return;
    }
    if (NewStance == EStance::Standing)
    {
        Movement->UnCrouch(false);
        if (bIsCrouched)
        {
            return;
        }
        Movement->bWantsToCrouch = false;
    }
    else
    {
        const float DesiredHeight = NewStance == EStance::Prone ? ProneHalfHeight : CrouchHalfHeight;
        Movement->SetCrouchedHalfHeight(DesiredHeight);
        Movement->Crouch(false);
        if (!FMath::IsNearlyEqual(GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(), DesiredHeight))
        {
            Movement->SetCrouchedHalfHeight(Stance == EStance::Prone ? ProneHalfHeight : CrouchHalfHeight);
            return;
        }
        Movement->bWantsToCrouch = true;
    }
    if (IsLocallyControlled() && Stance!=NewStance) Acoustics->Action(ESurvivalSound::Cloth);
    Stance = NewStance;
    UpdateMovementPresentation();
}

void ASurvivalCharacter::UpdateMovementPresentation()
{
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->MaxWalkSpeedCrouched = Stance == EStance::Prone ? ProneSpeed : CrouchSpeed;

    double EyeHeight = BaseEyeHeight;
    if (Stance == EStance::Crouched)
    {
        EyeHeight = 36.0;
    }
    else if (Stance == EStance::Prone)
    {
        EyeHeight = 4.0;
    }
    FirstPersonCamera->SetRelativeLocation(FVector(FirstPersonCamera->GetRelativeLocation().X, 0, EyeHeight));
    CameraBoom->SetRelativeLocation(FVector(0, 0, EyeHeight));
    GetMesh()->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() - BodyMeshBottom));
}

void ASurvivalCharacter::ToggleView()
{
    bThirdPerson = !bThirdPerson;
    FirstPersonCamera->SetActive(!bThirdPerson);
    ThirdPersonCamera->SetActive(bThirdPerson);
    GetMesh()->SetOwnerNoSee(!bThirdPerson);
    for (USkeletalMeshComponent* Part : GearMeshes) Part->SetOwnerNoSee(!bThirdPerson);
    UpdateSidearmView();
}

const UCameraComponent& ASurvivalCharacter::GetAimCamera() const
{
    return bThirdPerson ? *ThirdPersonCamera : *FirstPersonCamera;
}

bool ASurvivalCharacter::FindWorldAimHit(double Reach, FHitResult& Hit) const
{
    const UCameraComponent& Camera = GetAimCamera();
    const FVector Start = Camera.GetComponentLocation();
    const double Distance = Reach + FVector::Dist(Start, FirstPersonCamera->GetComponentLocation());
    return GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Camera.GetForwardVector() * Distance,
        ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(CrossroadsAim), false, this));
}

bool ASurvivalCharacter::HasReachTo(const FVector& Point, double Reach) const
{
    const FVector Eyes = FirstPersonCamera->GetComponentLocation();
    if (FVector::DistSquared(Eyes, Point) > FMath::Square(Reach))
    {
        return false;
    }

    // Stop just shy of the target surface so a crate does not occlude itself.
    const FVector End = Point - (Point - Eyes).GetSafeNormal() * 0.5;
    return !GetWorld()->LineTraceTestByChannel(Eyes, End, ECC_Visibility,
        FCollisionQueryParams(SCENE_QUERY_STAT(CrossroadsReach), false, this));
}

ASurvivalWorldDoor* ASurvivalCharacter::FindWorldDoor(FVector* ImpactPoint) const
{
    FHitResult Hit;
    if (!FindWorldAimHit(InteractReach, Hit) || !HasReachTo(Hit.ImpactPoint, InteractReach))
    {
        return nullptr;
    }
    if (ImpactPoint)
    {
        *ImpactPoint = Hit.ImpactPoint;
    }
    return Cast<ASurvivalWorldDoor>(Hit.GetActor());
}

FString ASurvivalCharacter::LiftPrompt() const
{
    FHitResult Hit;
    if (FindWorldAimHit(InteractReach,Hit))
        if (auto* Lift=Cast<ASurvivalAccessModule>(Hit.GetActor()); Lift && Lift->IsLift())
            return TEXT("Elevator out of service");
    return {};
}

void ASurvivalCharacter::ServerToggleWorldDoor_Implementation(ASurvivalWorldDoor* Door,
    FVector_NetQuantize10 ImpactPoint)
{
    if (HealthPoints <= 0 || bInventoryOpen || !IsValid(Door) || ImpactPoint.ContainsNaN())
    {
        return;
    }
    const FVector Eyes = FirstPersonCamera->GetComponentLocation();
    const FVector ToDoor = ImpactPoint - Eyes;
    FHitResult Hit;
    // Recheck reach and occlusion using the authority's position. Remote cameras are client-driven.
    if (ToDoor.SizeSquared() > FMath::Square(InteractReach + 1.0)
        || !GetWorld()->LineTraceSingleByChannel(Hit, Eyes, ImpactPoint + 3.0 * ToDoor.GetSafeNormal(),
            ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(WorldDoorReach), false, this))
        || Hit.GetActor() != Door)
    {
        return;
    }
    if (!Door->TryToggle(GetActorLocation()))
    {
        if (APlayerController* Player = Cast<APlayerController>(GetController()))
        {
            Player->ClientMessage(TEXT("Doorway is blocked."));
        }
    }
}

ASurvivalSupplyCrate* ASurvivalCharacter::FindSupplyCrate(FVector* ImpactPoint) const
{
    FHitResult Hit;
    if (FindWorldAimHit(InteractReach, Hit) && HasReachTo(Hit.ImpactPoint, InteractReach))
    {
        if (ImpactPoint)
        {
            *ImpactPoint = Hit.ImpactPoint;
        }
        auto* Crate = Cast<ASurvivalSupplyCrate>(Hit.GetActor());
        return Crate && Crate->IsSearchable() ? Crate : nullptr;
    }
    return nullptr;
}

bool ASurvivalCharacter::CanReachLoot(const ASurvivalSupplyCrate* Crate, FVector ImpactPoint) const
{
    if (HealthPoints <= 0 || !IsValid(Crate) || !Crate->IsSearchable() || ImpactPoint.ContainsNaN()) return false;

    const FVector Eyes = FirstPersonCamera->GetComponentLocation();
    const FVector ToCrate = ImpactPoint - Eyes;
    FHitResult Hit;
    return ToCrate.SizeSquared() <= FMath::Square(InteractReach + 1.0)
        && GetWorld()->LineTraceSingleByChannel(Hit, Eyes, ImpactPoint + 3.0 * ToCrate.GetSafeNormal(),
            ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(ScavengeReach), false, this))
        && Hit.GetActor() == Crate;
}

void ASurvivalCharacter::ServerScavenge_Implementation(ASurvivalSupplyCrate* Crate, FVector_NetQuantize10 ImpactPoint)
{
    if (!CanReachLoot(Crate, ImpactPoint) || Crate->IsDepleted()) return;

    SearchImpactPoint = ImpactPoint;
    if (Crate->HasBeenSearched())
    {
        SearchProgress.Remove(Crate->GetLootId());
        bSearchingContainer = false;
        ClientSearchTime(0, false);
        ShowContainer(*Crate, true);
        return;
    }

    bViewingContainer = false;
    SearchingContainer = Crate;
    ActiveSearchId = Crate->GetLootId();
    FSearchProgress* Entry = SearchProgress.Find(ActiveSearchId);
    if (!Entry || Entry->Seed != Crate->GetLootSeed())
        Entry = &SearchProgress.Add(ActiveSearchId, FSearchProgress{Crate->GetLootSeed(), Crate->GetSearchDuration()});
    bSearchingContainer = true;
    ClientSearchTime(Entry->SecondsLeft, false);
}

void ASurvivalCharacter::UpdateContainerSearch(float DeltaSeconds)
{
    if (bViewingContainer)
    {
        ASurvivalSupplyCrate* Crate = ServerContainer.Get();
        if (!CanReachLoot(Crate, SearchImpactPoint) || !Crate->HasBeenSearched())
        {
            ServerCloseContainer_Implementation();
        }
        else if (Crate->GetLootRevision() != ServerSeenLootRevision)
            ShowContainer(*Crate, false);
    }

    if (!bSearchingContainer) return;
    ASurvivalSupplyCrate* Crate = SearchingContainer.Get();
    FSearchProgress* Entry = SearchProgress.Find(ActiveSearchId);
    if (!CanReachLoot(Crate, SearchImpactPoint) || !Entry || Entry->Seed != Crate->GetLootSeed())
    {
        bSearchingContainer = false;
        ClientSearchTime(0, false);
        return;
    }

    if (!Crate->HasBeenSearched() && (Entry->SecondsLeft -= DeltaSeconds) > 0) return;

    const bool bFirstSearch = Crate->FinishSearch(LootGameStage);
    if (bFirstSearch)
    {
        Progression.AwardPractice(ETraining::Scavenging, 35);
        Progression.AwardXP(8);
    }
    SearchProgress.Remove(ActiveSearchId);
    bSearchingContainer = false;
    ClientSearchTime(0, bFirstSearch);
    ShowContainer(*Crate, true);
}

void ASurvivalCharacter::ClientSearchTime_Implementation(float Seconds, bool bFinished)
{
    SearchEndsAt = Seconds > 0 ? GetWorld()->GetTimeSeconds() + Seconds : 0;
    if (bFinished && !HasAuthority())
    {
        Progression.AwardPractice(ETraining::Scavenging, 35);
        Progression.AwardXP(8);
    }
}

float ASurvivalCharacter::GetSearchSecondsLeft() const
{
    return FMath::Max(0.0, SearchEndsAt - GetWorld()->GetTimeSeconds());
}

void ASurvivalCharacter::ShowContainer(ASurvivalSupplyCrate& Crate, bool bOpenMenu)
{
    if (Crate.IsDepleted())
    {
        ServerCloseContainer_Implementation();
        return;
    }
    if (bOpenMenu && !bViewingContainer) USurvivalAcoustics::WorldEvent(this, ESurvivalSound::LootOpen, Crate.GetActorLocation());
    ServerContainer = &Crate;
    bViewingContainer = true;
    ServerSeenLootRevision = Crate.GetLootRevision();
    ClientShowContainer(&Crate, Crate.GetSlots(), ServerSeenLootRevision, bOpenMenu);
}

void ASurvivalCharacter::ClientShowContainer_Implementation(ASurvivalSupplyCrate* Crate,
    const TArray<FSurvivalLootSlot>& Slots, int32 Revision, bool bOpenMenu)
{
    if (Crate && (HealthPoints <= 0 || (!bOpenMenu && LootContainer.Get() != Crate))) return;
    const bool bWasOpen = HasOpenContainer();
    LootContainer = Crate;
    if (Crate) ContainerSlots = Slots;
    else ContainerSlots.Reset();
    ContainerRevision = Crate ? Revision : 0;
    const bool bIsOpen = HasOpenContainer();
    if (bIsOpen) bAimHeld = false;
    if (bWasOpen != bIsOpen)
    {
        if (bIsOpen && Crate->IsPlayerStorage() && !bInventoryOpen)
        {
            bOpenedPackForStorage = true;
            SetInventoryOpen(true);
        }
        if (!bIsOpen && bOpenedPackForStorage)
        {
            bOpenedPackForStorage = false;
            SetInventoryOpen(false);
        }
        if (APlayerController* Player = Cast<APlayerController>(GetController()))
            if (ASurvivalHUD* HUD = Cast<ASurvivalHUD>(Player->GetHUD()))
                HUD->SetLootVisible(*this, bIsOpen);
    }
}

void ASurvivalCharacter::CloseContainer()
{
    CancelReloadGesture();
    if (!HasOpenContainer() && !bViewingContainer) return;
    if (!HasAuthority())
        ClientShowContainer_Implementation(nullptr, TArray<FSurvivalLootSlot>{}, 0, false);
    ServerCloseContainer();
}

void ASurvivalCharacter::ServerCloseContainer_Implementation()
{
    if (bViewingContainer && ServerContainer.IsValid()) USurvivalAcoustics::WorldEvent(this, ESurvivalSound::LootClose, ServerContainer->GetActorLocation());
    ServerContainer.Reset();
    bViewingContainer = false;
    ClientShowContainer(nullptr, TArray<FSurvivalLootSlot>{}, 0, false);
}

const FSurvivalLootSlot* ASurvivalCharacter::GetContainerSlot(int32 Index) const
{
    return ContainerSlots.IsValidIndex(Index) ? &ContainerSlots[Index] : nullptr;
}

namespace
{
bool PlaceLootStack(TArray<FSurvivalPackCell>& Pack, const FSurvivalLootSlot& Loot, int32 Target, int32 WeaponId = INDEX_NONE)
{
    const int32 Limit = Loot.GearIndex != INDEX_NONE ? MAX_int32 : SurvivalItemMaxStack(Loot.Item());
    FSurvivalPackCell Incoming = Loot.ToPackCell();
    Incoming.WeaponId = WeaponId;
    if (Incoming.GearIndex!=INDEX_NONE) Incoming.Quality=FMath::Max(1,Incoming.Quality);
    const auto Matches = [&Loot, Limit](const FSurvivalPackCell& Cell)
    {
        return Limit > 1 && !Cell.IsEmpty() && Cell.Item == Loot.Item() && Cell.GearIndex == Loot.GearIndex && (Loot.GearIndex==INDEX_NONE || (Cell.Quality==FMath::Max(1,Loot.Quality) && Cell.Dye==Loot.Dye));
    };
    if (Target != INDEX_NONE)
    {
        if (!Pack.IsValidIndex(Target)) return false;
        auto& Destination = Pack[Target];
        if (Destination.IsEmpty()) Destination = Incoming;
        else if (Matches(Destination) && Destination.Count <= Limit - Loot.Count) Destination.Count += Loot.Count;
        else return false;
        return true;
    }

    int32 Capacity = 0;
    for (const auto& Cell : Pack)
    {
        if (Cell.IsEmpty()) Capacity += FMath::Min(Limit, Loot.Count - Capacity);
        else if (Matches(Cell)) Capacity += FMath::Clamp(Limit - Cell.Count, 0, Loot.Count - Capacity);
        if (Capacity >= Loot.Count) break;
    }
    if (Capacity < Loot.Count)
    {
        if (Pack.Num() + ASurvivalCharacter::PackRowWidth > ASurvivalCharacter::MaxPackCells) return false;
        Pack.AddDefaulted(ASurvivalCharacter::PackRowWidth);
    }

    int32 Remaining = Loot.Count;
    for (auto& Cell : Pack)
    {
        if (!Matches(Cell)) continue;
        const int32 Moved = FMath::Clamp(Limit - Cell.Count, 0, Remaining);
        Cell.Count += Moved;
        Remaining -= Moved;
        if (Remaining == 0) return true;
    }
    for (auto& Cell : Pack)
    {
        if (!Cell.IsEmpty()) continue;
        Cell = Incoming;
        Cell.Count = FMath::Min(Remaining, Limit);
        Remaining -= Cell.Count;
        if (Remaining == 0) return true;
    }
    return false;
}

}

void ASurvivalCharacter::TakeContainerLoot(int32 Index, int32 PackTarget)
{
    if (!LootContainer.IsValid()) return;
    TArray<FSurvivalPackCell> Preview = Pack;
    TArray<int32> Indices;
    for (int32 Slot = 0; Slot < ContainerSlots.Num(); ++Slot)
    {
        if (Index != INDEX_NONE && Slot != Index) continue;
        const auto& Loot = ContainerSlots[Slot];
        if (Loot.IsEmpty()) continue;
        if (PlaceLootStack(Preview, Loot, PackTarget)) Indices.Add(Slot);
    }
    if (!Indices.IsEmpty())
        ServerTakeContainerLoot(LootContainer.Get(), ContainerRevision, Indices, PackTarget);
}

bool ASurvivalCharacter::ValidateContainer(ASurvivalSupplyCrate* Crate, int32 Revision)
{
    if (!bViewingContainer || ServerContainer.Get() != Crate || !CanReachLoot(Crate, SearchImpactPoint) ||
        !Crate->HasBeenSearched())
        return false;
    if (Crate->GetLootRevision() == Revision) return true;
    ShowContainer(*Crate, false);
    return false;
}

void ASurvivalCharacter::ServerTakeContainerLoot_Implementation(ASurvivalSupplyCrate* Crate,
    int32 Revision, const TArray<int32>& Indices, int32 PackTarget)
{
    if (!ValidateContainer(Crate, Revision) || Indices.Num() > ASurvivalSupplyCrate::MaxLootSlots ||
        (PackTarget != INDEX_NONE && (PackTarget < 0 || PackTarget >= MaxPackCells || Indices.Num() != 1)))
        return;

    const bool bApplyAppraisal = !Crate->IsDroppedLoot() && !Crate->IsPlayerStorage();
    const auto Taken = Crate->TakeLoot(Indices);
    for (const auto& Loot : Taken)
        if (Loot.GearIndex != INDEX_NONE) for (int32 I=0; I<Loot.Count; ++I) OwnedGear.Emplace(Loot.GearIndex,FMath::Clamp(Loot.Quality,1,999),Loot.Dye);
    if (!Taken.IsEmpty()) ClientReceiveLoot(Taken, PackTarget, bApplyAppraisal);
    if (IsValid(Crate)) ShowContainer(*Crate, false);
    else
    {
        ServerCloseContainer_Implementation();
    }
}

bool ASurvivalCharacter::DepositContainerLoot(int32 PackSlot, int32 Target, bool bHalf)
{
    auto* Crate = LootContainer.Get();
    if (!HasAuthority() || !Crate || !Crate->IsPlayerStorage() || !ValidateContainer(Crate, ContainerRevision) ||
        !Pack.IsValidIndex(PackSlot) || Pack[PackSlot].IsEmpty()) return false;
    auto& Cell = Pack[PackSlot];
    FSurvivalLootSlot Goods;
    Goods.ItemId = static_cast<uint8>(Cell.Item);
    Goods.Count = bHalf ? (Cell.Count + 1) / 2 : Cell.Count;
    Goods.Quality = Cell.Quality;
    Goods.GearIndex = Cell.GearIndex;
    Goods.Dye = Cell.Dye;
    Goods.Generator = Cell.Generator;
    if (IsWeaponItem(Cell.Item))
    {
        if (!WeaponItems.IsValidIndex(Cell.WeaponId)) return false;
        const auto& Gun = WeaponItems[Cell.WeaponId];
        Goods.Quality = Gun.Assembly.GetQuality();
        Goods.Firearm = Gun.Firearm;
        Goods.StoredAmmo = Gun.Ammo;
        Goods.StoredLoad = static_cast<uint8>(Gun.Load);
        Goods.InstalledMods = Gun.Mods;
        for (int32 Index=0; Index<FSurvivalWeaponAssembly::SlotsFor(Cell.Item); ++Index)
            Goods.StoredParts.Add(Gun.Assembly.GetPartQuality(Index));
    }
    if (!Crate->Deposit(Target, Goods)) return false;
    if (IsWeaponItem(Cell.Item))
    {
        if (InspectedWeaponId == Cell.WeaponId) { InspectedWeaponId = INDEX_NONE; InspectedWeapon = ESurvivalItem::None; }
        SelectedWeaponId = INDEX_NONE;
        WeaponItems[Cell.WeaponId].Item = ESurvivalItem::None;
        if (Cell.Item == ESurvivalItem::Sidearm) bHasSidearm = GetItemCount(Cell.Item) > 0;
        if (Cell.Item == ESurvivalItem::Rifle) bHasRifle = GetItemCount(Cell.Item) > 0;
    }
    else if (Cell.GearIndex != INDEX_NONE)
        for (int32 N=0; N<Goods.Count; ++N) OwnedGear.RemoveSingle(FIntVector(Cell.GearIndex,Cell.Quality,Cell.Dye));
    else if (!IsAttachmentItem(Cell.Item) && !SurvivalItemHasQuality(Cell.Item))
        ChangeItemCount(Cell.Item,-Goods.Count);
    Cell.Count -= Goods.Count;
    if (!Cell.Count) Cell = {};
    SyncPack();
    ShowContainer(*Crate,false);
    return true;
}

void ASurvivalCharacter::MoveContainerLoot(int32 From, int32 To, bool bSplit)
{
    if (LootContainer.IsValid())
        ServerMoveContainerLoot(LootContainer.Get(), ContainerRevision, From, To, bSplit);
}

void ASurvivalCharacter::ServerMoveContainerLoot_Implementation(ASurvivalSupplyCrate* Crate,
    int32 Revision, int32 From, int32 To, bool bSplit)
{
    if (!ValidateContainer(Crate, Revision)) return;
    Crate->MoveLoot(From, To, bSplit);
    ShowContainer(*Crate, false);
}

void ASurvivalCharacter::ClientReceiveLoot_Implementation(const TArray<FSurvivalLootSlot>& Taken,
    int32 PackTarget, bool bApplyAppraisal)
{
    if (!Taken.IsEmpty()) Acoustics->Action(ESurvivalSound::Gear);
    StoreInventoryLoot(Taken, PackTarget, bApplyAppraisal);
}

void ASurvivalCharacter::StoreInventoryLoot(TConstArrayView<FSurvivalLootSlot> Taken, int32 PackTarget, bool bApplyAppraisal)
{
    for (const auto& Loot : Taken)
    {
        const auto Item = Loot.Item();

        if (Loot.GearIndex != INDEX_NONE && !HasAuthority())
        {
            if (PackTarget != INDEX_NONE) PendingGearTargets.Add(Loot.GearIndex, PackTarget);
            continue; // The replicated OwnedGear array supplies the actual item.
        }
        int32 WeaponId = INDEX_NONE;
        if (IsWeaponItem(Item))
        {
            const int32 Quality = Loot.Quality > 0 ? Loot.Quality : FSurvivalWeaponAssembly::FactoryQuality;
            FWeaponInstance Instance{Item, {}, Item == ESurvivalItem::Sidearm ? SidearmCapacity : 1, 0};
            Instance.Firearm = FirearmIndex(Item, Loot.Firearm);
            Instance.Mods = Loot.InstalledMods;
            if (Instance.Firearm == 1) Instance.Mods |= 1ull << FactoryScope;
            const auto& Definition = Arsenal[Instance.Firearm];
            Instance.Ammo = Item == ESurvivalItem::Sidearm || Definition.AutomaticInterval > 0.f
                ? Definition.Capacity : Item == ESurvivalItem::Rifle ? 1 : 0;
            Instance.Assembly.Initialize(Item, Quality);
            if (Loot.StoredAmmo != INDEX_NONE)
            {
                Instance.Ammo = Loot.StoredAmmo;
                Instance.Load = static_cast<ESurvivalItem>(Loot.StoredLoad);
                Instance.Mods = Loot.InstalledMods;
                for (int32 Part = 0; Part < Loot.StoredParts.Num(); ++Part)
                    Instance.Assembly.SwapPart(Part, Loot.StoredParts[Part]);
            }
            WeaponId = WeaponItems.IndexOfByPredicate([](const auto& Entry){ return Entry.Item == ESurvivalItem::None; });
            if (WeaponId == INDEX_NONE) WeaponId = WeaponItems.Add(Instance);
            else WeaponItems[WeaponId] = Instance;

            if (Item == ESurvivalItem::Sidearm && !bHasSidearm)
            {
                EquipSidearm();
            }
            else if (Item == ESurvivalItem::Rifle && !bHasRifle)
            {
                bHasRifle = true;
                UpdateSidearmView();
            }
        }
        bool bPlaced = PlaceLootStack(Pack, Loot, PackTarget, WeaponId);
        if (!bPlaced && PackTarget != INDEX_NONE) bPlaced = PlaceLootStack(Pack, Loot, INDEX_NONE, WeaponId);
        if (Loot.GearIndex != INDEX_NONE) continue;
        if (IsAttachmentItem(Item) || SurvivalItemHasQuality(Item) || WeaponId != INDEX_NONE)
        {
            if (!bPlaced)
            {
                auto Cell = Loot.ToPackCell();
                Cell.WeaponId = WeaponId;
                PendingLootItems.Add(Cell);
            }
        }
        else
        {
            if (!bPlaced && Item==ESurvivalItem::GeneratorKit)
                PendingLootItems.Add(Loot.ToPackCell());
            FSurvivalLoot Grant;
            if (int32* Count = Grant.StackCount(Item))
            {
                *Count = Loot.Count;
                constexpr int32 AppraisalBonus[] = {0, 1, 2, 4};
                const int32 Appraisal = FMath::Clamp(Progression.Rank(ETraining::LootAppraisal), 0, 3);
                const int32 Bonus = bApplyAppraisal
                    ? (Progression.Rank(ETraining::Scavenging) - 1) / 25 + AppraisalBonus[Appraisal] : 0;
                Grant.Materials.Timber += FMath::Min(Bonus, Grant.Materials.Timber);
                Grant.Materials.Stone += FMath::Min(Bonus, Grant.Materials.Stone);
                Inventory.Add(Grant.Materials);
                Items.Add(Grant.Items);
            }
        }
    }
}

bool ASurvivalCharacter::FindPlanAimHit(double Reach, FHitResult& Hit) const
{
    const UCameraComponent& Camera = GetAimCamera();
    const FVector Start = Camera.GetComponentLocation();
    FHitResult Blocker;
    const FVector End = FindWorldAimHit(Reach, Blocker) ? Blocker.ImpactPoint :
        Start + Camera.GetForwardVector() *
        (Reach + FVector::Dist(Start, FirstPersonCamera->GetComponentLocation()));

    return GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_GameTraceChannel1,
        FCollisionQueryParams(SCENE_QUERY_STAT(SelectBuildPlan), false, this))
        && HasReachTo(Hit.ImpactPoint, Reach);
}

FSurvivalPlanTarget ASurvivalCharacter::FindPlan() const
{
    FHitResult Hit;
    if (FindPlanAimHit(InteractReach, Hit))
    {
        if (ASurvivalBuildChunk* Chunk = Cast<ASurvivalBuildChunk>(Hit.GetActor()))
        {
            return Chunk->GetPlanTarget(Hit);
        }
    }
    return {};
}

FSurvivalMaterials ASurvivalCharacter::GetPlannedCost() const
{
    const ASurvivalGameMode* GameMode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    return GameMode ? GameMode->GetPlannedCost() : FSurvivalMaterials{};
}

void ASurvivalCharacter::ServerUseRoofLadder_Implementation(AActor* Ladder, FVector_NetQuantize10 ImpactPoint)
{
    if (!IsValid(Ladder) || !Ladder->ActorHasTag(TEXT("CrossroadsRoofLadder")) || HealthPoints <= 0 || bInventoryOpen)
    {
        return;
    }
    const FVector Eyes = FirstPersonCamera->GetComponentLocation();
    const FVector Ray = ImpactPoint - Eyes;
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RoofLadder), false, this);
    if (ImpactPoint.ContainsNaN() || Ray.Size() > InteractReach + 1 ||
        !GetWorld()->LineTraceSingleByChannel(Hit, Eyes, ImpactPoint + Ray.GetSafeNormal()*3, ECC_Visibility, Query)
        || Hit.GetActor() != Ladder)
    {
        return;
    }
    FVector Center, Extent;
    Ladder->GetActorBounds(false, Center, Extent);
    const double Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const double Roof = Center.Z + Extent.Z - 100;
    const bool bDescending = GetActorLocation().Z - Half > Roof - 35;
    FVector Bottom(Center.X, Center.Y, Center.Z - Extent.Z + Half + 3);
    FVector Top(Center.X, Center.Y, Roof + Half + 3);
    const FVector Landing = Top + Ladder->GetActorForwardVector()*160;
    const FVector Path[] = {GetActorLocation(), bDescending ? Top : Bottom,
        bDescending ? Bottom : Top, bDescending ? Bottom : Landing};
    Query.AddIgnoredActor(Ladder);
    const FCollisionShape Capsule = FCollisionShape::MakeCapsule(GetCapsuleComponent()->GetScaledCapsuleRadius(), Half);
    for (int32 Step = 1; Step < UE_ARRAY_COUNT(Path); ++Step)
    {
        if (GetWorld()->SweepTestByProfile(Path[Step-1], Path[Step], FQuat::Identity,
                GetCapsuleComponent()->GetCollisionProfileName(), Capsule, Query))
        {
            return;
        }
    }
    GetCharacterMovement()->StopMovementImmediately();
    USurvivalAcoustics::WorldEvent(this,ESurvivalSound::Metal,Path[3]);
    SetActorLocation(Path[3], false, nullptr, ETeleportType::TeleportPhysics);
    ForceNetUpdate();
}

void ASurvivalCharacter::Interact()
{
    if (HealthPoints <= 0) return;
    if (HasOpenContainer())
    {
        CloseContainer();
        return;
    }
    if (bInventoryOpen) return;
    if (MountedBike) { ServerBikeAction(MountedBike, GetActorLocation(), 4, 0, 0, {}); return; }
    FHitResult BikeHit;
    if (!bBuildMode && FindWorldAimHit(InteractReach, BikeHit) && HasReachTo(BikeHit.ImpactPoint, InteractReach))
    {
        if (PowerInteract(BikeHit)) return;
        if (auto* Bike = Cast<ASurvivalBicycle>(BikeHit.GetActor()))
        {
            TargetBike = Bike;
            BikeContact = BikeHit.ImpactPoint;
            BikePressTime = GetWorld()->GetTimeSeconds();
            return;
        }
    }
    if (FieldInteract()) return;
    FHitResult LadderHit;
    if (FindWorldAimHit(InteractReach, LadderHit) && IsValid(LadderHit.GetActor()) &&
        LadderHit.GetActor()->ActorHasTag(TEXT("CrossroadsRoofLadder")))
    {
        ServerUseRoofLadder(LadderHit.GetActor(), FVector_NetQuantize10(LadderHit.ImpactPoint));
        return;
    }
    FVector InteractionPoint;
    if (ASurvivalWorldDoor* Door = FindWorldDoor(&InteractionPoint))
    {
        ServerToggleWorldDoor(Door, FVector_NetQuantize10(InteractionPoint));
        return;
    }
    const FSurvivalPlanTarget Target = FindPlan();
    if (const FSurvivalBuildPlacement* Plan = Target.GetPlan())
    {
        if (!HasAuthority())
        {
            FHitResult Hit;
            const int32 Cost = Plan->GetPiece().Cost.Timber;
            if (!bFieldRequestPending && CanFinish(*Plan) && Cost > 0 && Inventory.Timber >= Cost && FindPlanAimHit(InteractReach, Hit))
            {
                bFieldRequestPending = true;
                PendingFieldItem = ESurvivalItem::Timber;
                PendingMaterialCount = Cost;
                Inventory.Timber -= Cost;
                ServerActOnPlan(Target.Chunk, Target.PlanIndex, *Plan, FVector_NetQuantize10(Hit.ImpactPoint), true);
            }
            return;
        }
        if (ASurvivalGameMode* GameMode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
            GameMode && CanFinish(*Plan))
        {
            if (GameMode->FinishPlan(Target, Inventory))
            {
                Progression.AwardPractice(ETraining::Construction, 12);
                Progression.AwardXP(12);
            }
        }
    }
    else if (ASurvivalSupplyCrate* Crate = FindSupplyCrate(&InteractionPoint))
    {
        if (!Crate->IsDepleted())
            ServerScavenge(Crate, FVector_NetQuantize10(InteractionPoint));
    }
    else
    {
        FHitResult Hit;
        if (FindWorldAimHit(InteractReach, Hit) && HasReachTo(Hit.ImpactPoint, InteractReach))
        {
            if (ASurvivalBuildChunk* Chunk = Cast<ASurvivalBuildChunk>(Hit.GetActor()))
            {
                const auto* Shared = Chunk->FindFinished(Hit);
                if (!HasAuthority() && Shared && Shared->Tier != INDEX_NONE)
                {
                    const bool bDoor = !bBuildMode && Shared->Placement.GetPiece().bDoorFrame;
                    const uint8 Action = bDoor ? (Shared->Door.IsValid() ? 0 : 1) : 2;
                    if (bFieldRequestPending || (Action == 2 && Shared->Health >= Shared->MaxHealth)) return;
                    const auto Cost = Action == 1 ? ESurvivalItem::TimberDoor : ESurvivalItem::Timber;
                    if (Action != 0 && GetItemCount(Cost) < 1) return;
                    bFieldRequestPending = true;
                    if (Action != 0)
                    {
                        PendingFieldItem = Cost;
                        ChangeItemCount(Cost,-1);
                        SyncPack();
                    }
                    ServerUseBuiltPiece(Chunk, Shared->StructureId, Action, FVector_NetQuantize10(Hit.ImpactPoint));
                    return;
                }
                if (const FSurvivalFinishedPiece* Piece = Shared;
                    !bBuildMode && Piece && Piece->Placement.GetPiece().bDoorFrame)
                {
                    if (Piece->Door.IsValid())
                    {
                        if (Chunk->TryToggleDoor(Hit, GetActorLocation()))
                        {
                            return;
                        }
                    }
                    else if (Items.TimberDoors > 0 && Chunk->TryInstallDoor(Hit))
                    {
                        --Items.TimberDoors;
                        Progression.AwardPractice(ETraining::Construction, 12);
                        Progression.AwardXP(12);
                        return;
                    }
                    if (APlayerController* Player = Cast<APlayerController>(GetController()))
                    {
                        Player->ClientMessage(!Piece->Door.IsValid() && Items.TimberDoors == 0
                            ? TEXT("Craft a timber door first.") : TEXT("Doorway is blocked."));
                    }
                }
                else
                {
                    const float BaseRepair = GetItemCount(ESurvivalItem::SalvageTools) > 0 ? 45.0f : 30.0f;
                    const int32 RepairHealth = FMath::RoundToInt(BaseRepair * Progression.Effect(ETraining::Construction)
                        * Progression.Effect(ETraining::Repair) * Progression.Effect(ETraining::BasicCraft));
                    if (Chunk->RepairFinished(Hit, Inventory, RepairHealth))
                    {
                        Progression.AwardPractice(ETraining::Construction, 8);
                        Progression.AwardPractice(ETraining::Repair, 12);
                        Progression.AwardXP(8);
                    }
                }
            }
        }
    }
}

const FSurvivalFinishedPiece* ASurvivalCharacter::FindFinishedPiece() const
{
    FHitResult Hit;
    if (FindWorldAimHit(InteractReach, Hit) && HasReachTo(Hit.ImpactPoint, InteractReach))
    {
        if (const ASurvivalBuildChunk* Chunk = Cast<ASurvivalBuildChunk>(Hit.GetActor()))
        {
            return Chunk->FindFinished(Hit);
        }
    }
    return nullptr;
}

void ASurvivalCharacter::EquipSidearm()
{
    bHasSidearm = true;
    if (!IsValid(Sidearm)) Sidearm = GetWorld()->SpawnActor<ASurvivalSidearm>();
    if (ScopeTexture && Sidearm)
    {
        ScopeCapture->HideActorComponents(Sidearm.Get(), false);
    }
    UpdateSidearmView();
}

USkeletalMeshComponent* ASurvivalCharacter::ThirdPersonWeaponRig() const
{
    if (!bThirdPerson || MountedBike || bBuildMode || bInventoryOpen || HealthPoints<=0 || Consuming!=ESurvivalItem::None ||
        !IsWeaponItem(GetHotbarItem(ActiveHotbarSlot))) return nullptr;
    auto* Rig = IsSidearmSelected() ? SidearmViewmodel.Get() : RifleViewmodel.Get();
    return Rig && Rig->DoesSocketExist(TEXT("GripPalmRight")) ? Rig : nullptr;
}

void ASurvivalCharacter::UpdateSidearmView()
{
    RefreshPrimitiveTool();
    UpdateFirearmModel();
    if (!ThirdPersonWeaponRig()) WeaponSwayRoot->SetRelativeLocation(FVector::ZeroVector);
    UpdateRifleView();
    HeldWeaponSurface->SetHiddenInGame(!HeldWeaponSurface->GetStaticMesh() || Consuming!=ESurvivalItem::None || MountedBike || bThirdPerson || bBuildMode
        || bInventoryOpen || HealthPoints <= 0 || !IsWeaponItem(GetHotbarItem(ActiveHotbarSlot)));
    const bool bVisible = Consuming==ESurvivalItem::None && !MountedBike && IsSidearmSelected() && !bBuildMode && !bInventoryOpen && HealthPoints > 0;
    SidearmViewmodel->SetHiddenInGame(!bVisible || (bThirdPerson && !ThirdPersonWeaponRig()) || !bViewmodelReady);
    RefreshAttachments();
    if (!Sidearm)
    {
        return;
    }

    const FName Hand(TEXT("RightHand"));
    if (bThirdPerson)
    {
        const bool bHandAvailable = GetMesh()->DoesSocketExist(Hand);
        Sidearm->SetActorHiddenInGame(!bVisible || !bHandAvailable || ThirdPersonWeaponRig());
        if (bHandAvailable)
        {
            Sidearm->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, Hand);
            Sidearm->SetActorRelativeRotation(FRotator(0, 0, 90));
        }
    }
    else
    {
        Sidearm->SetActorHiddenInGame(true);
    }
}

const TCHAR* ASurvivalCharacter::GetWeaponLabel(ESurvivalItem Weapon) const
{
    return GetInstanceLabel(Weapon, GetWeaponId(Weapon));
}

const TCHAR* ASurvivalCharacter::GetInstanceLabel(ESurvivalItem Weapon, int32 Id) const
{
    if (!IsWeaponItem(Weapon) || !WeaponItems.IsValidIndex(Id) || WeaponItems[Id].Item != Weapon) return SurvivalItemName(Weapon);
    return Arsenal[FirearmIndex(Weapon, WeaponItems[Id].Firearm)].Label;
}

int32 ASurvivalCharacter::WeaponCapacity(ESurvivalItem Family) const
{
    const int32 Id = Toolbelt[ActiveHotbarSlot].WeaponId;
    const int32 Model = WeaponItems.IsValidIndex(Id) ? WeaponItems[Id].Firearm : INDEX_NONE;
    if (Model == PumpShotgunModel && HasWeaponMod(Family, ExtendedTube)) return Arsenal[Model].Capacity + 3;
    return Arsenal[FirearmIndex(Family, Model)].Capacity * (HasWeaponMod(Family, ExtendedMagazine) ? 2 : 1);
}

float ASurvivalCharacter::ActiveAutomaticInterval() const
{
    const int32 Model = GetFirearmModel(Toolbelt[ActiveHotbarSlot].WeaponId);
    return Model >= 0 && Model < UE_ARRAY_COUNT(Arsenal) ? Arsenal[Model].AutomaticInterval : 0.f;
}

ESurvivalItem ASurvivalCharacter::ActiveAmmo() const
{
    const int32 Id=GetToolbeltWeaponId(ActiveHotbarSlot);
    if (!WeaponItems.IsValidIndex(Id)) return ESurvivalItem::None;
    const auto& Gun=WeaponItems[Id];
    return Gun.Load==ESurvivalItem::None ? FirearmAmmo(Gun.Item,Gun.Firearm) : Gun.Load;
}

int32 ASurvivalCharacter::GetReserveAmmo() const
{
    return GetItemCount(ActiveAmmo());
}

int32 ASurvivalCharacter::GetRifleReserve() const
{
    return GetItemCount(ActiveAmmo());
}

void ASurvivalCharacter::UpdateFirearmModel()
{
    const auto& Active = Toolbelt[ActiveHotbarSlot];
    const bool bWeapon = IsWeaponItem(Active.Item);
    if (!bWeapon || !WeaponItems.IsValidIndex(Active.WeaponId)) return;
    const int32 Model = FirearmIndex(Active.Item, WeaponItems[Active.WeaponId].Firearm);
    if (Model == EquippedFirearm) return;
    BowNock = nullptr;
    ArrowMaterialSlot = INDEX_NONE;
    bShowsArrow = true;
    BowNockSeconds = 0.;
    SidearmAimedShotAt = -1.;
    EquippedFirearm = Model;
    const bool bPistol = Active.Item == ESurvivalItem::Sidearm;
    UStaticMeshComponent* WorldPart = bPistol ? (Sidearm ? Sidearm->GetWeaponMesh() : nullptr) : RifleWorldMesh.Get();
    UStaticMesh* Surface = FirearmWorldMesh(Model);
    if (WorldPart)
    {
        WorldPart->EmptyOverrideMaterials();
        WorldPart->SetStaticMesh(Surface);
        if (Surface)
            WorldPart->SetRelativeTransform(PlaceWeaponSurface(WorldPart, FirearmLength[Model],
                FRotator(0, bPistol ? 0 : 90, 0), bPistol ? FVector(-5,0,1) : FVector(0,-12,0)));
    }
    auto* View = bPistol ? SidearmViewmodel.Get() : RifleViewmodel.Get();
    View->EmptyOverrideMaterials();
    View->SetSkeletalMesh(nullptr);
    if (bPistol)
    {
        bViewmodelReady = false;
        ViewmodelIdle = ViewmodelWalk = ViewmodelFire = ViewmodelReload = ViewmodelReloadEmpty = nullptr;
        CurrentViewmodelAnimation = nullptr;
    }
    else
    {
        RifleHold = RifleWalk = RifleFire = RifleReload = nullptr;
        CurrentRifleAnimation = nullptr;
        RifleAnimationPhase = INDEX_NONE;
    }
    bAlignIronRotation = false;
    HeldWeaponSurface->SetStaticMesh(nullptr);
    const auto UseStaticSurface = [&]
    {
        View->SetSkeletalMesh(nullptr);
        if (bPistol) bViewmodelReady = false;
        else RifleHold = nullptr;
        UE_LOG(LogTemp, Warning, TEXT("Missing prepared first-person rig for %s. Static model: %s"),
            Arsenal[Model].Label, *GetNameSafe(Surface));
        HeldWeaponSurface->EmptyOverrideMaterials();
        HeldWeaponSurface->SetStaticMesh(Surface);
        if (!Surface) return;
        const FTransform Pose = PlaceWeaponSurface(HeldWeaponSurface, FirearmLength[Model], FRotator::ZeroRotator,
            bPistol ? FVector(30, 12, -17) : FVector(8, 12, -16));
        HeldWeaponSurface->SetRelativeTransform(Pose);
        HeldSurfaceHip = Pose.GetLocation();
        const FVector Rail = HeldWeaponSurface->DoesSocketExist(TEXT("MountOptic")) ?
            HeldWeaponSurface->GetSocketTransform(TEXT("MountOptic"), RTS_Component).GetLocation() : Surface->GetBounds().Origin;
        HeldSurfaceAim = FVector(36, 0, -2) - Pose.TransformVector(Rail);
    };
    if (IsFieldWeapon(Active.Item))
    {
        const bool bArchery = Active.Item != ESurvivalItem::Knife;
        const FString Directory = FString::Printf(TEXT("/Game/Art/Crossroads/Arsenal/%s/%s/"), Arsenal[Model].Asset,
            bArchery ? TEXT("NockHands") : TEXT("FieldHands"));
        if (bArchery) BowNock = LoadObject<UAnimSequence>(nullptr, *(Directory + TEXT("NockFumble")), nullptr, LOAD_NoWarn);
        auto* Rig = LoadObject<USkeletalMesh>(nullptr, *(Directory + TEXT("Rig0.Rig0")), nullptr, LOAD_NoWarn);
        RifleHold = LoadObject<UAnimSequence>(nullptr, *(Directory + TEXT("Presentation0.Presentation0")), nullptr, LOAD_NoWarn);
        if (!Rig || !RifleHold || !Surface)
        {
            UseStaticSurface();
            return;
        }
        View->SetSkeletalMesh(Rig);
        for (const FName Slot : View->GetMaterialSlotNames())
            if (Slot.ToString().Contains(TEXT("NockedArrow"))) ArrowMaterialSlot = View->GetMaterialIndex(Slot);
        RefreshViewmodelGear(View);
        View->PlayAnimation(RifleHold, false);
        View->SetPlayRate(0.f);
        View->SetPosition(0.f, false);
        View->TickAnimation(0.f, false);
        View->RefreshBoneTransforms(nullptr);
        const FTransform Rear = View->GetSocketTransform(TEXT("MountRear"), RTS_Component);
        const FVector Front = View->GetSocketTransform(TEXT("MountMuzzle"), RTS_Component).GetLocation();
        const double Fit = FirearmLength[Model] / FMath::Max(.01, FVector::Dist(Rear.GetLocation(), Front));
        const FQuat Facing = Rear.GetRotation().Inverse();
        const FVector Grip = Active.Item == ESurvivalItem::Crossbow ? FVector(12,14,-17) :
            Active.Item == ESurvivalItem::Knife ? FVector(35,16,-18) : FVector(43,16,-12);
        RifleHip = Grip - Facing.RotateVector(Rear.GetLocation() * Fit);
        const FVector Sight = View->GetSocketTransform(TEXT("MountOptic"), RTS_Component).GetLocation();
        RifleAim = FVector(42,0,-2.5) - Facing.RotateVector(Sight * Fit);
        View->SetRelativeTransform(FTransform(Facing, RifleHip, FVector(Fit)));
        return;
    }
    if (Model < 2)
    {
        if (bPistol) LoadSidearmViewmodel(); else LoadRifleViewmodel();
        if (bPistol ? !bViewmodelReady : !RifleHold) UseStaticSurface();
        return;
    }
    const bool bService = Model == PythonModel || Model == DesertEagleModel || Model == PumpShotgunModel;
    const auto Path = [Model, bService](const TCHAR* Name)
    {
        const TCHAR* Folder = bService ? TEXT("SurvivorGrip") : Model >= 5 ? TEXT("SightActions") :
            Model == 4 ? TEXT("CombinedArms") : TEXT("OpticArms");
        return FString::Printf(TEXT("/Game/Art/Crossroads/Arsenal/%s/%s/%s.%s"), Arsenal[Model].Asset, Folder, Name, Name);
    };
    auto* Rig = LoadObject<USkeletalMesh>(nullptr, *Path(TEXT("Rig0")), nullptr, LOAD_NoWarn);
    const auto Clip = [&](const TCHAR* Name) { return LoadObject<UAnimSequence>(nullptr, *Path(Name), nullptr, LOAD_NoWarn); };
    UAnimSequence* Presentation = Clip(TEXT("Presentation0"));
    if (!Rig || !Presentation)
    {
        UseStaticSurface();
        return;
    }
    View->SetSkeletalMesh(Rig);
    RefreshViewmodelGear(View);
    const auto Bounds = Rig->GetBounds();
    const double Scale = (bPistol ? 65.0 : 100.0) / FMath::Max(1.0, Bounds.BoxExtent.GetMax() * 2);
    View->SetRelativeScale3D(FVector(Scale));
    View->SetRelativeRotation(FRotator::ZeroRotator);
    const FVector Hip = FVector(40, 8, -16) - Bounds.Origin * Scale;
    View->SetRelativeLocation(Hip);
    if (bPistol)
    {
        ViewmodelHip = Hip;
        ViewmodelAim = Hip + FVector(0,-8,5);
        SidearmHipRotation = SidearmAimRotation = FQuat::Identity;
        ViewmodelIdle = Presentation;
        ViewmodelWalk = Clip(TEXT("Walk"));
        ViewmodelFire = Clip(TEXT("Fire"));
        ViewmodelReload = Clip(TEXT("Reload"));
        ViewmodelReloadEmpty = ViewmodelReload;
        bViewmodelReady = true;
        CurrentViewmodelAnimation = nullptr;
    }
    else
    {
        RifleHip = Hip;
        RifleAim = Hip + FVector(0,-8,5);
        RifleWalk = Clip(TEXT("Walk"));
        RifleHold = Presentation;
        RifleFire = Clip(TEXT("Fire"));
        RifleReload = Clip(TEXT("Reload"));
        CurrentRifleAnimation = nullptr;
    }
    View->PlayAnimation(Presentation, false);
    View->SetPlayRate(1.f);
    View->SetPosition(0.f, false);
    View->TickAnimation(0.f, false);
    View->RefreshBoneTransforms(nullptr);
    if (View->DoesSocketExist(TEXT("GunRear")) && View->DoesSocketExist(TEXT("GunFront")) && View->DoesSocketExist(TEXT("GunTop")))
    {
        const FVector Rear = View->GetSocketTransform(TEXT("GunRear"), RTS_Component).GetLocation();
        const FVector Front = View->GetSocketTransform(TEXT("GunFront"), RTS_Component).GetLocation();
        const FVector Top = View->GetSocketTransform(TEXT("GunTop"), RTS_Component).GetLocation();
        const FVector Barrel = Front - Rear;
        FVector SightRear = Top;
        FVector Forward = Barrel;
        FVector Up = Top - Rear;
        if (bService)
        {
            // GunRear/GunFront measure overall length. The replacement meshes
            // have a separate sight axis, particularly the canted Python.
            if (!View->DoesSocketExist(TEXT("RearSight")) || !View->DoesSocketExist(TEXT("FrontSight")) ||
                !View->DoesSocketExist(TEXT("SightUp")))
            {
                UseStaticSurface();
                return;
            }
            SightRear = View->GetSocketTransform(TEXT("RearSight"), RTS_Component).GetLocation();
            Forward = View->GetSocketTransform(TEXT("FrontSight"), RTS_Component).GetLocation() - SightRear;
            Up = View->GetSocketTransform(TEXT("SightUp"), RTS_Component).GetLocation() - SightRear;
        }
        if (!FVector::CrossProduct(Forward, Up).IsNearlyZero() && !Barrel.IsNearlyZero())
        {
            const FQuat Alignment = FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat().Inverse();
            const double Lengths[] = {0, 0, 16, 22, 77, 59, 60, 30, 41};
            const double FitScale = (bService ? FirearmLength[Model] : Lengths[Model]) / Barrel.Size();
            const bool bAutomatic = Arsenal[Model].AutomaticInterval > 0.f;
            FVector HipEye = bAutomatic ? FVector(35, 16, -16) : FVector(bPistol ? 37 : 18, 12, -13);
            if (Model == PumpShotgunModel) HipEye = FVector(-35, 12, -12);
            const FVector HipPose = HipEye - Alignment.RotateVector(Rear * FitScale);
            const double EyeRelief = bPistol ? (bService ? SidearmEyeRelief : 42.) : (Model == PumpShotgunModel ? 14. : 16.);
            FVector AimPose = FVector(EyeRelief, 0, 0) - Alignment.RotateVector(SightRear * FitScale);
            if (bAutomatic)
            {
                // Rear aperture and front post in the ready-pose mesh frame, in cm.
                const FVector Apertures[] = {{-4.1,-.20,4.07},{8.3,.15,6.05},{.5,-.13,3.70},{2.45,.11,6.42}};
                const FVector Posts[] = {{49.1,-.20,4.50},{48.75,.15,6.00},{23.0,-.10,3.49},{27.05,.14,6.50}};
                const FVector Aperture = Apertures[Model-5];
                const FQuat Level = FRotationMatrix::MakeFromXZ(Posts[Model-5]-Aperture,FVector::UpVector).ToQuat().Inverse();
                RifleHipRotation = Alignment;
                RifleSightRotation = Level * Alignment;
                bAlignIronRotation = true;
                AimPose = FVector(24,0,0) - Level.RotateVector(Alignment.RotateVector(Rear * FitScale) + Aperture);
            }
            View->SetRelativeTransform(FTransform(Alignment, HipPose, FVector(FitScale)));
            if (bPistol)
            {
                SidearmHipRotation = SidearmAimRotation = Alignment;
                ViewmodelHip = HipPose;
                ViewmodelAim = AimPose;
            }
            else
            {
                RifleHip = HipPose;
                RifleAim = AimPose;
            }
        }
    }

}

void ASurvivalCharacter::LoadSidearmViewmodel()
{
    constexpr TCHAR MeshPath[] = TEXT("/Game/Art/Crossroads/Arsenal/Sidearm/OpticArms/SK_SidearmViewmodel.SK_SidearmViewmodel");
    USkeletalMesh* Arms = LoadObject<USkeletalMesh>(nullptr, MeshPath, nullptr, LOAD_NoWarn);
    if (!Arms)
    {
        return;
    }

    SidearmViewmodel->SetSkeletalMesh(Arms);
    RefreshViewmodelGear(SidearmViewmodel);
    const FName CameraBone(TEXT("Head_Cam_014"));
    if (!SidearmViewmodel->DoesSocketExist(CameraBone) || !SidearmViewmodel->DoesSocketExist(ViewmodelGripBone))
    {
        return;
    }
    const auto LoadClip = [](const TCHAR* Name)
    {
        const FString Path = FString::Printf(TEXT("/Game/Art/Crossroads/Arsenal/Sidearm/OpticArms/%s.%s"), Name, Name);
        return LoadObject<UAnimSequence>(nullptr, *Path);
    };
    ViewmodelIdle = LoadClip(TEXT("ViewmodelIdle"));
    ViewmodelWalk = LoadClip(TEXT("ViewmodelWalk"));
    ViewmodelFire = LoadClip(TEXT("ViewmodelFire"));
    ViewmodelReload = LoadClip(TEXT("ViewmodelReload"));
    ViewmodelReloadEmpty = LoadClip(TEXT("ViewmodelReloadEmpty"));
    if (ViewmodelIdle)
    {
        SidearmViewmodel->PlayAnimation(ViewmodelIdle, true);
        SidearmViewmodel->TickAnimation(0.f, false);
    }
    SidearmViewmodel->RefreshBoneTransforms(nullptr);
    const FTransform Eye = SidearmViewmodel->GetSocketTransform(CameraBone, RTS_Component);
    const FTransform Grip = SidearmViewmodel->GetSocketTransform(ViewmodelGripBone, RTS_Component);
    const FVector Reach = Grip.GetLocation() - Eye.GetLocation();
    if (Reach.Size2D() < UE_KINDA_SMALL_NUMBER)
    {
        return;
    }
    // Select the grip axis that points out from the authored camera, regardless of the imported basis.
    const FVector EyeToGrip = Reach.GetSafeNormal();
    FVector Forward = EyeToGrip;
    double BestAlignment = 0.0;
    for (const FVector& Axis : {FVector::ForwardVector, FVector::RightVector, FVector::UpVector})
    {
        const FVector Candidate = Grip.GetRotation().RotateVector(Axis);
        const double Alignment = FVector::DotProduct(Candidate, EyeToGrip);
        if (FMath::Abs(Alignment) > BestAlignment)
        {
            BestAlignment = FMath::Abs(Alignment);
            Forward = Candidate * FMath::Sign(Alignment);
        }
    }
    const FQuat CameraAlignment = FRotator(0, -Forward.Rotation().Yaw, 0).Quaternion();
    const double Scale = 43.0 / Reach.Size();
    SidearmViewmodel->SetRelativeScale3D(FVector(Scale));
    SidearmHipRotation = CameraAlignment;
    SidearmViewmodel->SetRelativeRotation(CameraAlignment);
    const FVector CameraOffset = CameraAlignment.RotateVector(Eye.GetLocation() * Scale);
    const FVector GripFromEye = CameraAlignment.RotateVector(Reach * Scale);
    ViewmodelHip = FVector(36, 12, -19) - CameraAlignment.RotateVector(Grip.GetLocation() * Scale);
    SidearmAimRotation = SidearmHipRotation;
    ViewmodelAim = FVector(10, -GripFromEye.Y, -GripFromEye.Z - 11) - CameraOffset;
    UpdateSidearmSightAlignment();
    SidearmViewmodel->SetRelativeLocation(ViewmodelHip);

    bViewmodelReady = ViewmodelIdle != nullptr;
    UpdateSidearmAnimation();
}

void ASurvivalCharacter::PlaySidearmAnimation(UAnimSequence* Sequence, bool bLoop)
{
    if (bViewmodelReady && Sequence && (!bLoop || !bPlayingSidearmLoop || Sequence != CurrentViewmodelAnimation.Get()))
    {
        bPlayingSidearmLoop = bLoop;
        CurrentViewmodelAnimation = Sequence;
        SidearmViewmodel->PlayAnimation(Sequence, bLoop);
        SidearmViewmodel->SetPlayRate(1.f);
    }
}

void ASurvivalCharacter::UpdateSidearmAnimation()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (IsSidearmSelected() && IsReloading())
    {
        int32 Due = 0;
        if (EquippedFirearm == PythonModel)
        {
            // The partial clips retain these original insertion frames before
            // blending into the close. A cancelled reload keeps seated rounds.
            constexpr double SeatedAt[] = {1.66, 2.50, 3.34, 4.19, 5.06, 6.05};
            const double ClipTime = (Now - (ReloadCompleteAt - SidearmReloadDuration)) * PythonReloadRate;
            while (PythonInsertsPlayed < PythonReloadRounds &&
                   (Now >= ReloadCompleteAt || ClipTime >= SeatedAt[PythonInsertsPlayed]))
            {
                ++PythonInsertsPlayed;
                ++Due;
            }
        }
        else if (Now >= ReloadCompleteAt)
        {
            Due = WeaponCapacity(ESurvivalItem::Sidearm);
        }
        const int32 Transfer = FMath::Min3(Due, GetReserveAmmo(), FMath::Max(0, WeaponCapacity(ESurvivalItem::Sidearm) - GetAmmo()));
        if (Transfer > 0)
        {
            WeaponItems[Toolbelt[ActiveHotbarSlot].WeaponId].Ammo += Transfer;
            ChangeItemCount(ActiveAmmo(), -Transfer);
        }
        if (Now >= ReloadCompleteAt) ReloadCompleteAt = -1.0;
    }
    if (IsSidearmSelected() && !IsReloading() && Now >= NextShotAt)
    {
        const bool bMoving = GetVelocity().SizeSquared2D() > FMath::Square(20.0);
        PlaySidearmAnimation(bMoving && !IsAimingSidearm() && ViewmodelWalk
            ? ViewmodelWalk.Get() : ViewmodelIdle.Get(), true);
    }
}

bool ASurvivalCharacter::IsAimingSidearm() const
{
    return !MountedBike && bAimHeld && bHasSidearm && GetWeaponAssembly(ESurvivalItem::Sidearm).IsComplete() && IsSidearmSelected() && !bThirdPerson && !bBuildMode && !bInventoryOpen && !IsReloading() && HealthPoints > 0;
}

void ASurvivalCharacter::PressAim()
{
    if (WheelMouse.IsValid()) return;
    if (!bInventoryOpen && HealthPoints > 0 && GetHotbarItem(ActiveHotbarSlot) == ESurvivalItem::Hammer)
    {
        HammerUpgrade();
        return;
    }
    bAimHeld = true;
}

void ASurvivalCharacter::ReleaseAim()
{
    bAimHeld = false;
}

UTextureRenderTarget2D* ASurvivalCharacter::GetScopeTexture() const
{
    return ScopeTexture.Get();
}

bool ASurvivalCharacter::IsAimingRifle() const
{
    return !MountedBike && bAimHeld && (RifleHold || HeldWeaponSurface->GetStaticMesh()) && bHasRifle && GetWeaponAssembly(ESurvivalItem::Rifle).IsComplete() && IsRifleSelected() && !bThirdPerson
        && !bBuildMode && !bInventoryOpen && !IsRifleReloading() && HealthPoints > 0
        && ((EquippedFirearm != 1 && EquippedFirearm != 4) || GetWorld()->GetTimeSeconds() >= RifleReadyAt);
}

void ASurvivalCharacter::UpdateSidearmSightAlignment()
{
    const FName FrontName(TEXT("FrontSight"));
    const FName RearName(TEXT("RearSight"));
    const FName UpName(TEXT("SightUp"));
    if (!SidearmViewmodel->DoesSocketExist(FrontName) || !SidearmViewmodel->DoesSocketExist(RearName)
        || !SidearmViewmodel->DoesSocketExist(UpName))
    {
        return;
    }
    const FVector Front = SidearmViewmodel->GetSocketTransform(FrontName, RTS_Component).GetLocation();
    const FVector Rear = SidearmViewmodel->GetSocketTransform(RearName, RTS_Component).GetLocation();
    const FVector SightLine = (Front - Rear).GetSafeNormal();
    const FVector SightUp = (SidearmViewmodel->GetSocketTransform(UpName, RTS_Component).GetLocation() - Rear).GetSafeNormal();
    if (!FVector::CrossProduct(SightLine, SightUp).IsNearlyZero())
    {
        // Align the sight line and remove the roll authored into the hip hold.
        SidearmAimRotation = FRotationMatrix::MakeFromXZ(SightLine, SightUp).ToQuat().Inverse();
        ViewmodelAim = FVector(SidearmEyeRelief, 0, 0)
            - SidearmAimRotation.RotateVector(Rear * SidearmViewmodel->GetRelativeScale3D().X);
    }
}

void ASurvivalCharacter::UpdateWeaponAim(float DeltaSeconds)
{
    const ESurvivalItem FieldItem = GetHotbarItem(ActiveHotbarSlot);
    if (IsFieldWeapon(FieldItem))
    {
        UpdateFieldPresentation(FieldItem, DeltaSeconds);
        return;
    }
    const bool bHipShotPlaying = SidearmAimedShotAt < 0. && GetWorld()->GetTimeSeconds() < NextShotAt && ViewmodelFire && CurrentViewmodelAnimation == ViewmodelFire;
    const bool bPistolAiming = IsAimingSidearm() && !bHipShotPlaying;
    const bool bThermal = HeldOptic == ThermalSight || HeldOptic == IRSight;
    const bool bMagnified = bThermal || HeldOptic == FactoryScope || HeldOptic == VariableScope;
    const bool bScopeAiming = bMagnified && (IsAimingRifle() || IsAimingSidearm()) && IsLocallyControlled();
    const float PreviousAim = AimBlend;
    AimBlend = FMath::FInterpConstantTo(AimBlend, bPistolAiming ? 1.0f : 0.0f, DeltaSeconds, 7.0f);
    ScopeBlend = FMath::FInterpConstantTo(ScopeBlend, bScopeAiming ? 1.0f : 0.0f, DeltaSeconds, 6.0f);

    const float PistolAlpha = FMath::SmoothStep(0.0f, 1.0f, AimBlend);
    const float RifleAlpha = FMath::SmoothStep(0.0f, 1.0f, ScopeBlend);
    const auto* ControllerPC = Cast<APlayerController>(Controller);
    const bool bVariable = HeldOptic == VariableScope;
    if (bVariable && ControllerPC && (PistolAlpha > .5f || RifleAlpha > .5f) && ControllerPC->WasInputKeyJustPressed(EKeys::Z))
        bHighOpticZoom = !bHighOpticZoom;
    FirstPersonCamera->SetFieldOfView(90.0f - (bVariable ? (bHighOpticZoom ? 65.f : 40.f) : 16.f) * PistolAlpha);
    if (bViewmodelReady && (AimBlend > 0.0f || PreviousAim > 0.0f))
    {
        // Track the idle pose. Leave the last alignment in place during recoil.
        if (CurrentViewmodelAnimation == ViewmodelIdle && EquippedFirearm != DesertEagleModel)
        {
            UpdateSidearmSightAlignment();
        }
        const double ShotAge = GetWorld()->GetTimeSeconds() - SidearmAimedShotAt;
        const double Kick = !ViewmodelFire && SidearmAimedShotAt >= 0.
            ? FMath::Square(FMath::Clamp(1.0 - ShotAge / .14, 0.0, 1.0)) * PistolAlpha : 0.;
        const FQuat Recoil = FRotator(2.4 * Kick, 0, 0).Quaternion();
        const FVector RearPivot(SidearmEyeRelief, 0, 0);
        const FVector Pose = FMath::Lerp(ViewmodelHip, ViewmodelAim, PistolAlpha);
        SidearmViewmodel->SetRelativeRotation(Recoil * FQuat::Slerp(SidearmHipRotation, SidearmAimRotation, PistolAlpha));
        SidearmViewmodel->SetRelativeLocation(RearPivot + Recoil.RotateVector(Pose - RearPivot) - FVector(2.0 * Kick, 0, 0));
    }
    if (HeldWeaponSurface->GetStaticMesh())
    {
        const float Blend = IsSidearmSelected() ? PistolAlpha :
            (RifleADS = FMath::FInterpConstantTo(RifleADS, IsAimingRifle() ? 1.f : 0.f, DeltaSeconds, 6.f));
        HeldWeaponSurface->SetRelativeLocation(FMath::Lerp(HeldSurfaceHip, HeldSurfaceAim, Blend));
    }

    if (RifleHold)
    {
        RifleADS = FMath::FInterpConstantTo(RifleADS, IsAimingRifle() ? 1.f : 0.f, DeltaSeconds, 6.f);
        if (bAlignIronRotation)
            RifleViewmodel->SetRelativeRotation(FQuat::Slerp(RifleHipRotation,RifleSightRotation,RifleADS));
        FVector Pose = FMath::Lerp(RifleHip, RifleAim, RifleADS);
        if (!RifleReload && IsRifleReloading())
        {
            const double Duration = RifleReloadDuration;
            const double Phase = FMath::Clamp((RifleReloadAt - GetWorld()->GetTimeSeconds()) / Duration, 0., 1.);
            Pose.Z -= 12 * FMath::Sin(PI * Phase);
        }
        if (!RifleFire && RifleReadyAt > GetWorld()->GetTimeSeconds())
            Pose.X -= 4 * FMath::Clamp((RifleReadyAt - GetWorld()->GetTimeSeconds()) / .14, 0., 1.);
        RifleCameraPose = Pose;
        RifleViewmodel->SetRelativeLocation(Pose);
    }
    if (const float OpenBlend = GetOpenSightBlend(); OpenBlend > 0.f)
        AlignLens(OpenBlend, IsSidearmSelected() ? SidearmEyeRelief : 23.);
    if (!bMagnified) ScopeBlend = 0.f;
    UpdateScopeCapture(RifleAlpha,bVariable);
}

float ASurvivalCharacter::GetOpenSightBlend() const
{
    if (HeldOptic != ReflexSight && HeldOptic != RailReflex && HeldOptic != HoloSight && HeldOptic != BowSight) return 0.f;
    if (!LensParent.IsValid() || bThirdPerson || bInventoryOpen || bBuildMode || HealthPoints <= 0) return 0.f;
    return IsSidearmSelected() ? AimBlend : RifleADS;
}

bool ASurvivalCharacter::HasHolographicReticle() const { return HeldOptic == HoloSight; }

bool ASurvivalCharacter::GetLensAperture(FVector& Center, FVector& Right, FVector& Up) const
{
    if (!LensParent.IsValid() || LensRadiusCm <= 0.) return false;
    Center = LensParent->GetComponentTransform().TransformPosition(LocalLensCenter);
    if (LensParent->DoesSocketExist(TEXT("OpticEye")))
    {
        const FQuat Frame = LensParent->GetSocketQuaternion(TEXT("OpticEye"));
        Right = Center + Frame.GetRightVector() * LensRadiusCm;
        Up = Center + Frame.GetUpVector() * LensRadiusCm;
    }
    else
    {
        Right = Center + FirstPersonCamera->GetRightVector() * LensRadiusCm;
        Up = Center + FirstPersonCamera->GetUpVector() * LensRadiusCm;
    }
    return true;
}

void ASurvivalCharacter::AlignLens(float Blend, double Relief)
{
    FVector Center, Right, Up;
    if (Blend <= 0.f || !GetLensAperture(Center, Right, Up)) return;
    // The authored pose is reapplied before this correction each frame.
    const FVector Desired = FirstPersonCamera->GetComponentTransform().TransformPosition(FVector(Relief,0,0));
    const FVector Shift = WeaponSwayRoot->GetComponentTransform().InverseTransformVector(Desired-Center)*Blend;
    UMeshComponent* View = LensParent.Get();
    if (View != HeldWeaponSurface.Get() && View != RifleViewmodel.Get() && View != SidearmViewmodel.Get())
        View = Cast<UMeshComponent>(View->GetAttachParent());
    if (View != HeldWeaponSurface.Get() && View != RifleViewmodel.Get() && View != SidearmViewmodel.Get()) return;
    View->SetRelativeLocation(View->GetRelativeLocation()+Shift);
    RifleCameraPose = RifleViewmodel->GetRelativeLocation();
}

void ASurvivalCharacter::UpdateScopeCapture(float Blend, bool bVariable)
{
    if (Blend <= 0.f || !IsLocallyControlled() || !LensParent.IsValid()) return;
    const double Relief = FMath::Max(double(GNearClippingPlane)+2., LensRadiusCm / .11);
    AlignLens(Blend, Relief);
    const double Zoom = bVariable ? (bHighOpticZoom ? 8. : 3.) : 4.;
    ScopeCapture->FOVAngle = FMath::RadiansToDegrees(2.*FMath::Atan(LensRadiusCm/(Relief*Zoom)));
    if (!ScopeTexture)
    {
        ScopeTexture = NewObject<UTextureRenderTarget2D>(this);
        ScopeTexture->ClearColor = FLinearColor::Black;
        ScopeTexture->InitCustomFormat(768, 768, PF_B8G8R8A8, false);
        ScopeCapture->TextureTarget = ScopeTexture;
        ScopeCapture->HiddenActors.AddUnique(this);
        if (Sidearm)
        {
            ScopeCapture->HideActorComponents(Sidearm.Get(), false);
        }
    }
    ScopeCapture->SetWorldRotation(WeaponAimDirection().Rotation());
    const bool bIRScope = HeldOptic == IRSight || HeldOptic == ThermalSight;
    const bool bGoggles = bNightVisionOn && WornNightDevice() != ENightDevice::None;
    UpdateSensorView(ScopeCapture->PostProcessSettings, ScopeSensor, bIRScope || bGoggles,
        bGoggles && !bIRScope, ScopeCapture->GetComponentLocation());
    ScopeCapture->CaptureSceneDeferred();
}

UAnimSequence* ASurvivalCharacter::ChooseReloadPose(UAnimSequence* Normal) const
{
    if (!Normal || FearPercent < 40) return Normal;
    const FString Path = Normal->GetOutermost()->GetName() + TEXT("Fumble");
    auto* Variant = LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn);
    return Variant ? Variant : Normal;
}

void ASurvivalCharacter::StartReload()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (HealthPoints <= 0 || bInventoryOpen || !bHasSidearm || !GetWeaponAssembly(ESurvivalItem::Sidearm).IsComplete() || !IsSidearmSelected() || IsReloading() || Now < NextShotAt
        || GetAmmo() >= WeaponCapacity(ESurvivalItem::Sidearm) || GetReserveAmmo() <= 0)
    {
        return;
    }
    UAnimSequence* Clip = GetAmmo() == 0 && ViewmodelReloadEmpty ? ViewmodelReloadEmpty.Get() : ViewmodelReload.Get();
    if (!Clip)
    {
        Clip = ViewmodelReloadEmpty.Get();
    }
    PythonReloadRounds = FMath::Min3(6, WeaponCapacity(ESurvivalItem::Sidearm) - GetAmmo(), GetReserveAmmo());
    PythonInsertsPlayed = 0;
    if (EquippedFirearm == PythonModel && PythonReloadRounds < 6)
    {
        const FString Path = FString::Printf(TEXT("/Game/Art/Crossroads/Arsenal/Python357/SurvivorGrip/Insert%d.Insert%d"),
            PythonReloadRounds, PythonReloadRounds);
        Clip = LoadObject<UAnimSequence>(nullptr, *Path);
    }
    Clip = ChooseReloadPose(Clip);
    const float Rate = HasWeaponMod(ESurvivalItem::Sidearm, QuickMagazine) ? 1.35f : 1.f;
    PythonReloadRate = Rate;
    const float Fallback = EquippedFirearm == PythonModel ? 1.88f + .85f * PythonReloadRounds : 1.4f;
    SidearmReloadDuration = (Clip ? Clip->GetPlayLength() : Fallback) / Rate;
    ReloadCompleteAt = Now + SidearmReloadDuration;
    PlaySidearmAnimation(Clip, false);
    SidearmViewmodel->SetPlayRate(Rate);
}

bool ASurvivalCharacter::ShowHitMarker() const
{
    return GetWorld()->GetTimeSeconds() < HitMarkerUntil;
}

void ASurvivalCharacter::PressTrigger()
{
    if (WheelMouse.IsValid()) return;
    if (MountedBike) return;
    if (TriggerWeapon != INDEX_NONE) return;
    const bool bAutomaticRifle = IsRifleSelected() && ActiveAutomaticInterval() > 0.f;
    bSawHeld = GetHotbarItem(ActiveHotbarSlot) == ESurvivalItem::Chainsaw &&
        HealthPoints > 0 && !bBuildMode && !bInventoryOpen && !HasOpenContainer();
    const int32 Before = GetAmmo();
    PrimaryAction();
    if (bAutomaticRifle)
    {
        if (!bBuildMode && !bInventoryOpen && !HasOpenContainer() && HealthPoints > 0 &&
            !IsRifleReloading() && GetRifleAmmo() > 0 && GetWeaponAssembly(ESurvivalItem::Rifle).IsComplete())
            TriggerWeapon = Toolbelt[ActiveHotbarSlot].WeaponId;
        return;
    }
    if (!IsSidearmSelected() || GetAmmo() >= Before) return;
    if (HasWeaponMod(ESurvivalItem::Sidearm, BurstTrigger)) BurstRemaining = 2;
    if (BurstRemaining > 0 || HasWeaponMod(ESurvivalItem::Sidearm, AutoTrigger))
        TriggerWeapon = Toolbelt[ActiveHotbarSlot].WeaponId;
}

void ASurvivalCharacter::ReleaseAutomatic()
{
    if (FieldDrawAt >= 0)
    {
        const double Charge = FieldDrawFraction();
        FieldDrawAt = -1;
        const auto Weapon = GetHotbarItem(ActiveHotbarSlot);
        if (Weapon >= ESurvivalItem::PrimitiveBow && Weapon <= ESurvivalItem::CompoundBow && Charge > .08
            && HealthPoints > 0 && !bBuildMode && !bInventoryOpen && !HasOpenContainer())
            ShootFieldArrow(Weapon, Charge);
    }
    if (BurstRemaining == 0) ReleaseTrigger();
}

void ASurvivalCharacter::PrimaryAction()
{
    if (Consuming!=ESurvivalItem::None) return;
    if (HealthPoints <= 0 || bInventoryOpen || HasOpenContainer())
    {
        return;
    }
    if (bBuildMode)
    {
        PlacePlan();
        return;
    }
    const auto Weapon = GetHotbarItem(ActiveHotbarSlot);
    if (IsModernTool(Weapon) || Weapon == ESurvivalItem::StoneSpear || Weapon == ESurvivalItem::StoneAxe)
    {
        UsePrimitiveTool(Weapon);
        return;
    }
    if (IsFieldWeapon(Weapon))
    {
        UseFieldWeapon(Weapon);
        return;
    }
    if (IsRifleSelected())
    {
        FireRifle();
        return;
    }
    if (!IsSidearmSelected())
    {
        UseToolbeltSlot(ActiveHotbarSlot);
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (!bHasSidearm || !GetWeaponAssembly(ESurvivalItem::Sidearm).IsComplete() || GetAmmo() <= 0 || IsReloading() || Now < NextShotAt)
    {
        return;
    }

    const FVector Muzzle = bThirdPerson && Sidearm && !Sidearm->IsHidden()
        ? Sidearm->GetActorTransform().TransformPosition(FVector(18, 0, 5))
        : FirstPersonCamera->GetComponentTransform().TransformPosition(
            FMath::Lerp(FVector(52, 9, -31), FVector(52, 0, -4), AimBlend));
    if (!FireRound(Muzzle, 5500.0, false))
    {
        return;
    }

    --WeaponItems[Toolbelt[ActiveHotbarSlot].WeaponId].Ammo;
    const bool bFastTrigger = HasWeaponMod(ESurvivalItem::Sidearm, AutoTrigger) || HasWeaponMod(ESurvivalItem::Sidearm, BurstTrigger);
    NextShotAt = Now + (bFastTrigger ? .12f : (ViewmodelFire ? ViewmodelFire->GetPlayLength() : .23f));
    const bool bAimedShot = bViewmodelReady && IsAimingSidearm();
    SidearmAimedShotAt = bAimedShot ? Now : -1.;
    if (ViewmodelFire) PlaySidearmAnimation(ViewmodelFire.Get(), false);
    else PlaySidearmAnimation(ViewmodelIdle.Get(), true);
    Acoustics->Shot(FirearmIndex(ESurvivalItem::Sidearm, GetFirearmModel(Toolbelt[ActiveHotbarSlot].WeaponId)), HasWeaponMod(ESurvivalItem::Sidearm, Suppressor));
    AddControllerPitchInput((bAimedShot ? -0.38f : -0.65f) * WeaponRecoil(ESurvivalItem::Sidearm));
}

double ASurvivalCharacter::FieldDrawFraction() const
{
    if (FieldDrawAt < 0) return 0.;
    const double Duration = HasWeaponMod(GetHotbarItem(ActiveHotbarSlot), BowBinding) ? .64 : .85;
    return FMath::Clamp((GetWorld()->GetTimeSeconds() - FieldDrawAt - BowNockSeconds) / Duration, 0., 1.);
}

void ASurvivalCharacter::UpdateFieldPresentation(ESurvivalItem Weapon, float DeltaSeconds)
{
    const bool bPlayable = HealthPoints > 0 && !bInventoryOpen && !bBuildMode && !HasOpenContainer();
    if (!bPlayable) FieldDrawAt = -1;
    const bool bAim = bPlayable && bAimHeld && !bThirdPerson && Weapon != ESurvivalItem::Knife;
    RifleADS = FMath::FInterpConstantTo(RifleADS, bAim ? 1.f : 0.f, DeltaSeconds, 6.f);
    AimBlend = 0.f;
    const bool bVariable = HasWeaponMod(Weapon, VariableScope);
    if (const auto* PC = Cast<APlayerController>(Controller); bAim && bVariable && PC && PC->WasInputKeyJustPressed(EKeys::Z))
        bHighOpticZoom = !bHighOpticZoom;
    ScopeBlend = bVariable && IsLocallyControlled() ? RifleADS : 0.f;
    const float Zoom = bVariable ? 0.f :
        HasWeaponMod(Weapon, BowSight) || HasWeaponMod(Weapon, ReflexSight) ? 19.f : 7.f;
    FirstPersonCamera->SetFieldOfView(90.f - Zoom * RifleADS);
    if (HeldWeaponSurface->GetStaticMesh())
        HeldWeaponSurface->SetRelativeLocation(FMath::Lerp(HeldSurfaceHip,HeldSurfaceAim,RifleADS));
    if (!RifleHold)
    {
        AlignLens(GetOpenSightBlend(), 23.);
        UpdateScopeCapture(ScopeBlend,bVariable);
        return;
    }
    RifleViewmodel->SetRelativeLocation(FMath::Lerp(RifleHip,RifleAim,RifleADS));
    const double Now = GetWorld()->GetTimeSeconds();
    const double Phase = Weapon == ESurvivalItem::Knife || Weapon == ESurvivalItem::Crossbow
        ? (FieldActionAt >= 0 && Now < FieldReadyAt ? (Now - FieldActionAt) / (FieldReadyAt - FieldActionAt) : 0.)
        : FieldDrawFraction();
    const bool bArrowVisible = Items.Arrows > 0 && (FieldDrawAt >= 0. || Now >= FieldReadyAt);
    if (ArrowMaterialSlot != INDEX_NONE && bArrowVisible != bShowsArrow)
    {
        bShowsArrow = bArrowVisible;
        RifleViewmodel->SetMaterial(ArrowMaterialSlot, bShowsArrow ? nullptr :
            LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Art/Crossroads/Arsenal/M_RemovedPart.M_RemovedPart")));
    }
    const bool bCrossbow = Weapon == ESurvivalItem::Crossbow;
    const double NockAge = bCrossbow ? Now - (FieldReadyAt - BowNockSeconds) : Now - FieldDrawAt;
    const bool bNocking = (bCrossbow ? FieldActionAt >= 0 : FieldDrawAt >= 0) &&
        BowNock && NockAge >= 0. && NockAge < BowNockSeconds;
    UAnimSequence* Clip = bNocking ? BowNock.Get() : RifleHold.Get();
    if (CurrentRifleAnimation != Clip)
    {
        CurrentRifleAnimation = Clip;
        RifleViewmodel->PlayAnimation(Clip, false);
        RifleViewmodel->SetPlayRate(0.f);
    }
    const double ActionPhase = bCrossbow && FieldActionAt >= 0 && Now < FieldReadyAt ?
        FMath::Clamp((Now-FieldActionAt)/(FieldReadyAt-BowNockSeconds-FieldActionAt), 0., 1.) : Phase;
    RifleViewmodel->SetPosition(bNocking ? NockAge : Clip->GetPlayLength()*ActionPhase, false);
    AlignLens(GetOpenSightBlend(), 23.);
    UpdateScopeCapture(ScopeBlend,bVariable);
}

void ASurvivalCharacter::UseFieldWeapon(ESurvivalItem Weapon)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < FieldReadyAt || !GetWeaponAssembly(Weapon).IsComplete()) return;
    if (Weapon == ESurvivalItem::Crossbow)
    {
        ShootFieldArrow(Weapon, 1.);
        return;
    }
    if (Weapon != ESurvivalItem::Knife)
    {
        if (Items.Arrows > 0 && FieldDrawAt < 0)
        {
            FieldDrawAt = Now;
            BowNockSeconds = FearPercent >= 40 && BowNock ? BowNock->GetPlayLength() : 0.;
        }
        return;
    }
    FieldActionAt = Now;
    Acoustics->Action(ESurvivalSound::BowLoose);
    FieldReadyAt = Now + (HasWeaponMod(Weapon, KnifeWrap) ? .56 : .7) * FearRecoveryScale();
    FHitResult Hit;
    if (!FindWeaponHit(175., Hit) || !HasReachTo(Hit.ImpactPoint, 175.)) return;
    if (auto* Animal = Cast<ASurvivalWildlife>(Hit.GetActor()); Animal && Animal->IsCarcass())
    {
        if (HasAuthority()) Animal->HarvestWith(*this,Weapon);
        else ServerResidentBlade(Hit.ImpactPoint);
        return;
    }
    const float Damage = (18.f + .032f * GetWeaponAssembly(Weapon).GetQuality()) * (HasWeaponMod(Weapon, KnifeBalance) ? 1.15f : 1.f);
    if (auto* Zombie = Cast<ASurvivalZombie>(Hit.GetActor()))
    {
        Zombie->HitByShot(this, FMath::RoundToInt(Damage));
        NotifyFieldHit(true, true);
    }
    else if (!HasAuthority() && Cast<ASurvivalResident>(Hit.GetActor()))
    {
        ServerResidentBlade(Hit.ImpactPoint);
    }
    else if (UGameplayStatics::ApplyDamage(Hit.GetActor(), Damage, GetController(), this, nullptr) > 0.f)
        NotifyFieldHit(false, true);
}

void ASurvivalCharacter::ShootFieldArrow(ESurvivalItem Weapon, double Charge)
{
    const bool bCrossbow = Weapon == ESurvivalItem::Crossbow;
    const auto Ammo = bCrossbow ? ESurvivalItem::Bolts : ESurvivalItem::Arrows;
    if (GetItemCount(Ammo) <= 0 || !GetWeaponAssembly(Weapon).IsComplete()) return;
    const float Damage = (bCrossbow ? 43.f : Weapon == ESurvivalItem::CompoundBow ? 36.f :
        Weapon == ESurvivalItem::WoodenBow ? 29.f : 22.f) + .025f * GetWeaponAssembly(Weapon).GetQuality();
    const FVector Origin = FirstPersonCamera->GetComponentLocation() + GetAimCamera().GetForwardVector() * 26.;
    if (!FireRound(Origin, 7000., false, Damage * (.4f + .6f * Charge), 1800.f + 2900.f * Charge)) return;
    Acoustics->Action(ESurvivalSound::BowLoose);
    ChangeItemCount(Ammo, -1);
    FieldActionAt = GetWorld()->GetTimeSeconds();
    BowNockSeconds = bCrossbow && FearPercent >= 40 && BowNock ? BowNock->GetPlayLength() : 0.;
    FieldReadyAt = FieldActionAt + (bCrossbow ? (HasWeaponMod(Weapon, BowBinding) ? .92 : 1.2) + BowNockSeconds : .22);
}

void ASurvivalCharacter::NotifyFieldHit(bool bHitZombie, bool bBlade)
{
    HitMarkerUntil = GetWorld()->GetTimeSeconds() + .15;
    if (bHitZombie && HealthPoints > 0)
    {
        Progression.AwardPractice(bBlade ? ETraining::BladeWeapons : ETraining::Archery, 10);
        Progression.AwardXP(10);
    }
}

bool ASurvivalCharacter::FireRound(const FVector& Origin, double Range, bool bRifleRound, float ArrowDamage, float ArrowSpeed)
{
    const UCameraComponent& Camera = GetAimCamera();
    FHitResult Aim;
    const FVector Target = FindWeaponHit(Range, Aim)
        ? Aim.ImpactPoint : Camera.GetComponentLocation() + WeaponAimDirection() * Range;
    const FVector Eyes = FirstPersonCamera->GetComponentLocation();
    FVector Muzzle = Origin;
    FHitResult Obstruction;
    if (GetWorld()->SweepSingleByChannel(Obstruction, Eyes, Muzzle, FQuat::Identity, ECC_Visibility,
        FCollisionShape::MakeSphere(1.0), FCollisionQueryParams(SCENE_QUERY_STAT(SidearmClearance), false, this))
        || FVector::DotProduct(Target - Muzzle, Camera.GetForwardVector()) <= 0.0)
    {
        Muzzle = Eyes;
    }
    const FVector Direction = (Target - Muzzle).GetSafeNormal();
    if (Direction.IsNearlyZero())
    {
        return false;
    }
    FActorSpawnParameters Parameters;
    Parameters.Owner = this;
    Parameters.Instigator = this;
    Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ASurvivalRound* Round = GetWorld()->SpawnActor<ASurvivalRound>(Muzzle, Direction.Rotation(), Parameters);
    if (Round && ArrowDamage > 0.f) Round->SetArrow(ArrowDamage, ArrowSpeed);
    const auto Ammo = ActiveAmmo();
    const auto* Load = FindAmmoLoad(Ammo);
    const int32 Quality = GetWeaponAssembly(bRifleRound ? ESurvivalItem::Rifle : ESurvivalItem::Sidearm).GetQuality();
    if (Round && ArrowDamage<=0 && Load)
    {
        const float Base = SurvivalImpact::ShotBase(Load->Family, Quality,
            Progression.Effect(bRifleRound ? ETraining::Rifles : ETraining::Pistols),
            Progression.Effect(bRifleRound ? ETraining::RifleTechnique : ETraining::PistolTechnique),
            TemporaryWeaponProficiency());
        Round->SetCartridge(Ammo, Base);
        if (Ammo==ESurvivalItem::ShotgunBuckshot)
            for (int32 Pellet=1; Pellet<6; ++Pellet)
                if (auto* Extra=GetWorld()->SpawnActor<ASurvivalRound>(Muzzle,FMath::VRandCone(Direction,.045f).Rotation(),Parameters))
                    Extra->SetCartridge(Ammo, Base);
    }
    if (Round && !HasAuthority())
        ServerResidentRound(Direction, ArrowDamage > 0.f ? 2 : bRifleRound ? 1 : 0, ArrowSpeed, static_cast<uint8>(Ammo), Quality);
    if (Round && ArrowDamage <= 0.f)
        RecentGunshots.Add(GetWorld()->GetTimeSeconds());
    return Round != nullptr;

}

void ASurvivalCharacter::ServerResidentRound_Implementation(FVector_NetQuantizeNormal Direction, uint8 Kind, float ArrowSpeed, uint8 AmmoId, int32 Quality)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (HealthPoints <= 0 || Now < NextResidentRound || Kind > 2 || Direction.ContainsNaN()
        || !FMath::IsFinite(ArrowSpeed) || Direction.IsNearlyZero()) return;
    FVector Eye;
    FRotator View;
    GetActorEyesViewPoint(Eye,View);
    if (FVector::DotProduct(GetBaseAimRotation().Vector(),Direction) < .75) return;
    NextResidentRound = Now + (Kind == 2 ? .22 : .08);
    const FTransform Pose(Direction.Rotation(),Eye);
    auto* Round = GetWorld()->SpawnActorDeferred<ASurvivalRound>(ASurvivalRound::StaticClass(),Pose,this,this,
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Round) return;
    Round->SetResidentOnly();
    Round->FinishSpawning(Pose);
    if (Kind == 2) Round->SetArrow(26.f,FMath::Clamp(ArrowSpeed,1800.f,4700.f));
    else if (const auto* Load=FindAmmoLoad(static_cast<ESurvivalItem>(AmmoId)))
    {
        const float Base=SurvivalImpact::ShotBase(Load->Family, Quality,
            Progression.Effect(Kind ? ETraining::Rifles : ETraining::Pistols),
            Progression.Effect(Kind ? ETraining::RifleTechnique : ETraining::PistolTechnique), TemporaryWeaponProficiency());
        Round->SetCartridge(Load->Item,Base);
        if (Load->Load == SurvivalImpact::Load::Buckshot)
            for (int32 Pellet=1; Pellet<6; ++Pellet)
            {
                FActorSpawnParameters Params;
                Params.Instigator=this;
                Params.Owner=this;
                if (auto* Extra=GetWorld()->SpawnActor<ASurvivalRound>(Eye,FMath::VRandCone(Direction,.045f).Rotation(),Params))
                {
                    Extra->SetResidentOnly();
                    Extra->SetCartridge(Load->Item,Base);
                }
            }
    }
    else Round->Destroy();
}

void ASurvivalCharacter::ServerResidentBlade_Implementation(FVector_NetQuantize10 Contact)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (HealthPoints<=0 || VisibleFieldTool!=static_cast<uint8>(ESurvivalItem::Knife) || Now < NextServerFieldAction || Contact.ContainsNaN()) return;
    FVector Eye;
    FRotator View;
    GetActorEyesViewPoint(Eye,View);
    const FVector Ray = Contact-Eye;
    if (Ray.SizeSquared()>FMath::Square(190.) || FVector::DotProduct(GetBaseAimRotation().Vector(),Ray.GetSafeNormal())<.65) return;
    FHitResult Hit;
    if (GetWorld()->LineTraceSingleByChannel(Hit,Eye,Contact+Ray.GetSafeNormal()*8.,ECC_Visibility,
        FCollisionQueryParams(SCENE_QUERY_STAT(ResidentBlade),false,this)))
    {
        if (auto* Carcass = Cast<ASurvivalWildlife>(Hit.GetActor()); Carcass && Carcass->IsCarcass())
        {
            NextServerFieldAction = Now+.56;
            Carcass->HarvestWith(*this, ESurvivalItem::Knife);
        }
        else if (auto* NPC = Cast<ASurvivalResident>(Hit.GetActor()); NPC && NPC->IsRaider())
        {
            NextServerFieldAction = Now+.56;
            UGameplayStatics::ApplyDamage(NPC,20.f,GetController(),this,nullptr);
        }
    }
}

void ASurvivalCharacter::ApplySniperClearance()
{
    if (EquippedFirearm != 1 || !CurrentRifleAnimation || bThirdPerson || !IsRifleSelected() ||
        (CurrentRifleAnimation != RifleFire && CurrentRifleAnimation != ActiveRifleReload)) return;

    // Use this frame's evaluated pose. Every marker is bound to its moving part.
    // Start from the uncorrected hip/ADS pose so the displacement cannot accumulate.
    const FTransform Local(RifleViewmodel->GetRelativeRotation(), RifleCameraPose, RifleViewmodel->GetRelativeScale3D());
    const auto& Bones = RifleViewmodel->GetComponentSpaceTransforms();
    double Nearest = TNumericLimits<double>::Max();
    for (const auto& Point : RifleClearancePoints)
    {
        if (!Bones.IsValidIndex(Point.PartBone)) continue;
        const FVector Position = Bones[Point.PartBone].TransformPosition(Point.PositionInPart);
        Nearest = FMath::Min(Nearest, Local.TransformPosition(Position).X);
    }
    const double Clearance = FMath::Max(0., double(GNearClippingPlane) + 3. - Nearest);
    RifleViewmodel->SetRelativeLocation(RifleCameraPose + FVector(Clearance, 0, 0));
}

void ASurvivalCharacter::LoadRifleViewmodel()
{
    USkeletalMesh* Arms = LoadObject<USkeletalMesh>(nullptr,
        TEXT("/Game/Art/Crossroads/Arsenal/Sniper/FittedArms/SK_SniperViewmodel.SK_SniperViewmodel"));
    if (!Arms)
    {
        return;
    }
    RifleViewmodel->SetSkeletalMesh(Arms);
    const auto& Reference = Arms->GetRefSkeleton();
    RifleClearancePoints.Reset(24);
    for (int32 Index = 0; Index < 24; ++Index)
    {
        const int32 BoneIndex = RifleViewmodel->GetBoneIndex(FName(*FString::Printf(TEXT("ActionClearance%d"), Index)));
        if (BoneIndex != INDEX_NONE)
            RifleClearancePoints.Add({Reference.GetParentIndex(BoneIndex), Reference.GetRefBonePose()[BoneIndex].GetLocation()});
    }
    RefreshViewmodelGear(RifleViewmodel);
    const auto LoadClip = [](const TCHAR* Name)
    {
        const FString Path = FString::Printf(TEXT("/Game/Art/Crossroads/Arsenal/Sniper/FittedArms/%s.%s"), Name, Name);
        return LoadObject<UAnimSequence>(nullptr, *Path);
    };
    RifleWalk = nullptr;
    RifleHold = LoadClip(TEXT("SniperHold"));
    RifleFire = LoadClip(TEXT("SniperFire"));
    RifleReload = LoadClip(TEXT("SniperReload"));
    if (RifleHold)
    {
        RifleViewmodel->PlayAnimation(RifleHold, true);
        RifleViewmodel->TickAnimation(0.f, false);
    }
    RifleViewmodel->RefreshBoneTransforms(nullptr);
    const FName Breech(TEXT("ViewBreech"));
    if (!RifleViewmodel->DoesSocketExist(SniperMuzzle) || !RifleViewmodel->DoesSocketExist(Breech))
    {
        return;
    }

    const FVector Rear = RifleViewmodel->GetSocketTransform(Breech, RTS_Component).GetLocation();
    const FVector Front = RifleViewmodel->GetSocketTransform(SniperMuzzle, RTS_Component).GetLocation();
    const FVector Barrel = Front - Rear;
    if (Barrel.Size2D() < UE_KINDA_SMALL_NUMBER)
    {
        return;
    }
    const double Scale = 88.6 / Barrel.Size();
    const FRotator Alignment = RifleViewmodel->DoesSocketExist(TEXT("MountOptic"))
        ? RifleViewmodel->GetSocketTransform(TEXT("MountOptic"),RTS_Component).GetRotation().Inverse().Rotator()
        : FRotator(0, -Barrel.Rotation().Yaw, 0);
    RifleViewmodel->SetRelativeRotation(Alignment);
    RifleViewmodel->SetRelativeScale3D(FVector(Scale));
    // Place the animated breech in the lower-right quadrant at hip height.
    RifleHip = FVector(14, 12, -14) - Alignment.RotateVector(Rear * Scale);
    const FVector Rail = RifleViewmodel->DoesSocketExist(TEXT("MountOptic"))
        ? RifleViewmodel->GetSocketTransform(TEXT("MountOptic"),RTS_Component).GetLocation() : Rear;
    const double RailScale = FVector::Dist(RifleViewmodel->GetSocketLocation(TEXT("MountRear")),
        RifleViewmodel->GetSocketLocation(TEXT("MountMuzzle")))/FirearmLength[1];
    RifleAim = FVector(32,0,-1.2*RailScale) - Alignment.RotateVector(Rail*Scale);
    RifleViewmodel->SetRelativeLocation(RifleHip);
}

void ASurvivalCharacter::UpdateRifleView()
{
    const bool bVisible = Consuming==ESurvivalItem::None && !MountedBike && ((bHasRifle && IsRifleSelected()) || IsFieldWeapon(GetHotbarItem(ActiveHotbarSlot))) && !bBuildMode && !bInventoryOpen && HealthPoints > 0;
    RifleViewmodel->SetHiddenInGame(!bVisible || (bThirdPerson && !ThirdPersonWeaponRig()) || !RifleHold);
    RifleWorldMesh->SetHiddenInGame(!bVisible || !bThirdPerson || ThirdPersonWeaponRig() ||
        !GetMesh()->DoesSocketExist(FName(TEXT("RightHand"))));
}

void ASurvivalCharacter::FireRifle()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (EquippedFirearm == PumpShotgunModel && GetRifleAmmo() > 0 && IsRifleReloading()) RifleReloadAt = -1.0;
    if (!bHasRifle || !GetWeaponAssembly(ESurvivalItem::Rifle).IsComplete() || GetRifleAmmo() <= 0 || IsRifleReloading() || Now < RifleReadyAt)
    {
        return;
    }
    const FVector Origin = FirstPersonCamera->GetComponentTransform().TransformPosition(FVector(74, 0, -13));
    if (!FireRound(Origin, 12000.0, true))
    {
        return;
    }
    --WeaponItems[Toolbelt[ActiveHotbarSlot].WeaponId].Ammo;
    CurrentRifleAnimation = nullptr;
    const float Interval = ActiveAutomaticInterval();
    const float ClipRate = (HasWeaponMod(ESurvivalItem::Rifle, FasterBolt) || HasWeaponMod(ESurvivalItem::Rifle, PumpActionKit)) ? 1.25f : 1.f;
    RifleShotEndsAt = Now + (RifleFire ? RifleFire->GetPlayLength() : Interval > 0.f ? .16f : 1.f) / ClipRate;
    RifleReadyAt = Interval > 0.f ? Now + Interval : RifleShotEndsAt;
    AddControllerPitchInput((Interval > 0.f ? -.35f : -1.35f) * WeaponRecoil(ESurvivalItem::Rifle));
    Acoustics->Shot(FirearmIndex(ESurvivalItem::Rifle, GetFirearmModel(Toolbelt[ActiveHotbarSlot].WeaponId)), HasWeaponMod(ESurvivalItem::Rifle, Suppressor));
}

void ASurvivalCharacter::ReloadRifle()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (bHasRifle && GetWeaponAssembly(ESurvivalItem::Rifle).IsComplete() && HealthPoints > 0 && !bInventoryOpen && !IsRifleReloading()
        && GetRifleAmmo() < WeaponCapacity(ESurvivalItem::Rifle) && GetRifleReserve() > 0 && Now >= RifleReadyAt)
    {
        CurrentRifleAnimation = nullptr;
        ActiveRifleReload = ChooseReloadPose(RifleReload);
        RifleReloadRate = HasWeaponMod(ESurvivalItem::Rifle, QuickMagazine) ? 1.35f : 1.f;
        ShotgunShells = EquippedFirearm == PumpShotgunModel ?
            FMath::Min(WeaponCapacity(ESurvivalItem::Rifle)-GetRifleAmmo(), GetRifleReserve()) : 0;
        ShotgunSeated = 0;
        const double Extra = FMath::Max(0, ShotgunShells-1)*SurvivalReloadPose::Loop;
        RifleReloadDuration = ((ActiveRifleReload ? ActiveRifleReload->GetPlayLength() : 2.1083) + Extra) / RifleReloadRate;
        RifleReloadAt = Now + RifleReloadDuration;
    }
}

void ASurvivalCharacter::UpdateRifle()
{
    const double Now = GetWorld()->GetTimeSeconds();
    const double ReloadTime = (Now - (RifleReloadAt - RifleReloadDuration))*RifleReloadRate;
    if (IsRifleSelected() && IsRifleReloading())
    {
        const int32 Space = FMath::Max(0, WeaponCapacity(ESurvivalItem::Rifle) - GetRifleAmmo());
        const int32 Due = ShotgunShells ? SurvivalReloadPose::ShotgunSeated(ReloadTime, ShotgunShells)-ShotgunSeated :
            Now >= RifleReloadAt ? Space : 0;
        const int32 Transfer = FMath::Min3(Due, Space, GetRifleReserve());
        if (Transfer > 0)
        {
            ChangeItemCount(ActiveAmmo(), -Transfer);
            WeaponItems[Toolbelt[ActiveHotbarSlot].WeaponId].Ammo += Transfer;
            if (ShotgunShells)
            {
                ShotgunSeated += Transfer;
                Acoustics->ShellSeated();
            }
        }
        if (Now >= RifleReloadAt) RifleReloadAt = -1.;
    }
    if (!IsRifleSelected()) return;
    const bool bWalk = RifleWalk && !IsAimingRifle() && GetVelocity().SizeSquared2D() > FMath::Square(20.0);
    UAnimSequence* Desired = bWalk ? RifleWalk.Get() : RifleHold.Get();
    if (IsRifleReloading() && ActiveRifleReload)
    {
        Desired = ShotgunShells && ReloadTime >= SurvivalReloadPose::LoopEnd ? RifleReload.Get() : ActiveRifleReload.Get();
    }
    else if (Now < RifleShotEndsAt && RifleFire)
    {
        Desired = RifleFire.Get();
    }
    const int32 Phase = IsRifleReloading() ? 2 : Now < RifleShotEndsAt ? 1 : 0;
    if (Desired && (Desired != CurrentRifleAnimation || Phase != RifleAnimationPhase))
    {
        RifleAnimationPhase = Phase;
        CurrentRifleAnimation = Desired;
        RifleViewmodel->PlayAnimation(Desired, Phase == 0);
        const bool bFire = Phase == 1 && RifleFire;
        const bool bReload = Phase == 2 && RifleReload;
        const float Rate = bFire && (HasWeaponMod(ESurvivalItem::Rifle, FasterBolt) || HasWeaponMod(ESurvivalItem::Rifle, PumpActionKit)) ? 1.25f :
            bReload ? RifleReloadRate :
            1.f;
        RifleViewmodel->SetPlayRate(bReload && ShotgunShells ? 0.f : Rate);
    }
    if (IsRifleReloading() && ShotgunShells && Desired)
        RifleViewmodel->SetPosition(SurvivalReloadPose::ShotgunClipTime(ReloadTime, ShotgunShells), false);
}

void ASurvivalCharacter::BuyTraining(ETraining Entry, int32 TargetRank)
{
    if (bInventoryOpen && HealthPoints > 0)
    {
        Progression.BuyThrough(Entry, TargetRank);
    }
}

void ASurvivalCharacter::NotifyRoundHit(bool bHitZombie, bool bRifleRound)
{
    if (bHitZombie && HealthPoints > 0)
    {
        Progression.AwardPractice(bRifleRound ? ETraining::Rifles : ETraining::Pistols, 10);
        Progression.AwardPractice(bRifleRound ? ETraining::RifleTechnique : ETraining::PistolTechnique, 10);
        Progression.AwardXP(10);
    }
    HitMarkerUntil = GetWorld()->GetTimeSeconds() + 0.15;
}

namespace
{
int32 CountLivingZombies(const TArray<TWeakObjectPtr<ASurvivalZombie>>& Group)
{
    int32 Count = 0;
    for (const TWeakObjectPtr<ASurvivalZombie>& Zombie : Group)
    {
        Count += Zombie.IsValid() ? 1 : 0;
    }
    return Count;
}
}

int32 ASurvivalCharacter::GetLivingNightHorde() const
{
    return HasAuthority() ? CountLivingZombies(NightHorde) : NightHordeCount;
}

int32 ASurvivalCharacter::GetEncounterStage() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    const int32 Days = Mode ? Mode->GetWorldMinutes() / 1440 : 0;
    return FMath::Clamp(1 + (EncounterValue-8)/8 + Days / 3, 1, 8);
}

void ASurvivalCharacter::ServerReportHordeActivity_Implementation(int32 Level, int64 Experience, int32 CarriedValue)
{
    if (GetWorld()->GetTimeSeconds() < NextHordeReport) return;
    NextHordeReport = GetWorld()->GetTimeSeconds() + 2.;
    ReportedHordeLevel = FMath::Clamp(Level, ReportedHordeLevel, FSurvivalProgression::LevelCap);
    ReportedExperience = FMath::Clamp<int64>(Experience, ReportedExperience, MAX_int32);
    ReportedCarriedValue = FMath::Clamp(CarriedValue, 0, 10000000);
}

double ASurvivalCharacter::CarriedLootValue() const
{
    double Total = 0.;
    const auto CountValue = [this, &Total](const FSurvivalPackCell& Cell)
    {
        if (Cell.Count <= 0) return;
        FSurvivalLootSlot Slot;
        Slot.ItemId = static_cast<uint8>(Cell.Item);
        Slot.GearIndex = Cell.GearIndex;
        Slot.Quality = Cell.Quality;
        if (WeaponItems.IsValidIndex(Cell.WeaponId))
        {
            Slot.Quality = GetWeaponQuality(Cell.WeaponId);
            Slot.InstalledMods = WeaponItems[Cell.WeaponId].Mods;
        }
        Total += static_cast<double>(SurvivalLootBudget::GetUnitValue(Slot)) * Cell.Count;
    };
    for (const auto& Cell : Pack) CountValue(Cell);
    for (const auto& Cell : Toolbelt) CountValue(Cell);
    for (const auto& Garment : WornGear)
        if (Garment.X>=0 && Garment.X<UE_ARRAY_COUNT(SurvivalGear)) Total+=SurvivalGear[Garment.X].LootValue;
    return Total;
}

void ASurvivalCharacter::UpdateHordePressure(double Now, bool bNight)
{
    const double Wealth = HordeWealth();
    const bool bActive = GetLivingNightHorde() > 0;
    HordePressure.Observe(Now, FSurvivalProgression::XPRequiredAt(HordeLevel()),
        FMath::Max(Progression.EarnedExperience, ReportedExperience), Wealth, bActive);
    if (bActive || Now < NextHordeSpawnAttempt) return;
    if (HordePressure.NeedsScouts())
    {
        NextHordeSpawnAttempt = Now + 15.;
        if (CountLivingZombies(HordeScouts) > 0 || StartNightHorde(true))
        {
            HordePressure.Warn(Now, HordePressure.Stage(HordeLevel(), Wealth));
            bHordeWarning = true;
            ForceNetUpdate();
        }
    }
    else if (HordePressure.Ready(Now, bNight))
    {
        NextHordeSpawnAttempt = Now + 15.;
        StartNightHorde();
    }
}

bool ASurvivalCharacter::StartNightHorde(bool bScouts)
{
    auto& Group = bScouts ? HordeScouts : NightHorde;
    if (!HasAuthority() || HealthPoints <= 0 || CountLivingZombies(Group) > 0)
    {
        return false;
    }

    Group.Reset();
    const int32 Stage = HordePressure.Stage(HordeLevel(), HordeWealth());
    const int32 TargetCount=bScouts ? 4 : 32;
    int32 Remaining=bScouts ? 8+ThreatPoints()/8 : 12+ThreatPoints()+2*Stage;
    const float Phase=FMath::FRandRange(0.f,360.f);
    for (int32 Attempt=0; Remaining>=4 && Attempt<TargetCount*3 && Group.Num()<TargetCount; ++Attempt)
    {
        const auto Member=SurvivalThreat::Choose(Remaining,Stage>=4 ? 3 : 1,[]{return FMath::FRand();});
        const FVector Direction=FVector::ForwardVector.RotateAngleAxis(Phase+Attempt*137.5,FVector::UpVector);
        const FVector Position=GetActorLocation()+Direction*FMath::FRandRange(2400.f,3800.f);
        if (auto* Enemy=ASurvivalZombie::SpawnOnGround(*GetWorld(),Position,static_cast<EEncounterEnemy>(Member.kind),Stage,true,Member.armor))
        {
            Remaining-=Enemy->ThreatCost();
            Group.Add(Enemy);
        }
    }
    if (!bScouts && !Group.IsEmpty())
    {
        NightHordeCount = Group.Num();
        bHordeWarning = false;
        HordePressure.StartRecovery(GetWorld()->GetTimeSeconds());
        ForceNetUpdate();
    }
    return !Group.IsEmpty();
}

void ASurvivalCharacter::CullDistantHorde()
{
    const auto Cull = [this](const auto& Member)
    {
        ASurvivalZombie* Enemy = Member.Get();
        if (Enemy && FVector::DistSquared(GetActorLocation(), Enemy->GetActorLocation()) > FMath::Square(16000.0))
        {
            Enemy->Destroy();
            return true;
        }
        return Enemy == nullptr;
    };
    NightHorde.RemoveAll(Cull);
    HordeScouts.RemoveAll(Cull);
    NightHordeCount = CountLivingZombies(NightHorde);
}

void ASurvivalCharacter::TestHordeNight()
{
    if (!bInventoryOpen && HealthPoints > 0)
    {
        if (auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
        {
            Mode->TriggerHordeTest(*this);
        }
    }
}

void ASurvivalCharacter::TakeSurvivalDamage(int32 Amount, bool bEnemyStrike)
{
    if (HealthPoints <= 0 || Amount <= 0) return;
    if (HasAuthority())
    {
        FearState.Injure(FMath::Min(HealthPoints, Amount), CurrentStress());
        FearPercent = FMath::RoundToInt(FearState.Value);
        if (bEnemyStrike || Amount>=4) USurvivalAcoustics::WorldEvent(this, ESurvivalSound::PlayerHurt, GetActorLocation());
        if (bEnemyStrike) LastEnemyStrike = GetWorld()->GetTimeSeconds();
    }
    HealthPoints = FMath::Max(0, HealthPoints - Amount);
    if (HealthPoints == 0)
    {
        CloseContainer();
        SetInventoryOpen(false);
        bBuildMode = false;
        ReloadCompleteAt = -1.0;
        RifleReloadAt = -1.0;
        UpdateSidearmView();
        GetCharacterMovement()->DisableMovement();
    }
}

void ASurvivalCharacter::ReceiveStrike(int32 Amount, SurvivalInjury::Source Weapon, const FVector& Contact, float Threat)
{
    if (!HasAuthority() || HealthPoints <= 0) return;
    using namespace SurvivalInjury;
    const FVector Local=GetActorTransform().InverseTransformPosition(Contact);
    const float HalfHeight=GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    const float Height=Local.Z / HalfHeight;
    Zone Region=Height>.65f ? Zone::Head : Height<-.25f ? Zone::Leg : Height<.08f ? Zone::Abdomen : Zone::Chest;
    if (Region==Zone::Chest && FMath::Abs(Local.Y)>.78f*GetCapsuleComponent()->GetUnscaledCapsuleRadius()) Region=Zone::Arm;
    Protection Armor=Protection::None;
    for (FIntVector Worn : WornGear)
    {
        const int32 Index=Worn.X;
        const FString Id=SurvivalGear[Index].Id;
        const FString Slot=SurvivalGear[Index].Slot;
        if (Armor==Protection::None && ((Region==Zone::Leg && Slot==TEXT("Legs")) ||
            ((Region==Zone::Chest || Region==Zone::Abdomen) && (Slot==TEXT("Torso") || Slot==TEXT("Body") || Slot==TEXT("Vest")))))
            Armor=Protection::Fabric;
        // Reference: NIJ 0101.07 (torso armor). These are fictional loadout categories, not product ratings.
        // https://nij.ojp.gov/library/publications/ballistic-resistance-body-armor-nij-standard-010107
        // Game loadouts assume a fitted insert for the plate carrier and soft lining for the flak vest.
        if (Region==Zone::Chest && Id==TEXT("modern_tactical_vest_plate_carrier")) Armor=Protection::Plate;
        if (Region==Zone::Chest && Id==TEXT("body_armor_flak_jacket_remaster_pack")) Armor=Protection::Soft;
        if (Region==Zone::Head && FString(SurvivalGear[Index].Slot)==TEXT("Helmet") &&
            Id!=TEXT("caraqule_military_hat_ushanka")) Armor=Protection::Impact;
    }
    Amount=Injuries.strike(Weapon,Region,Armor,Amount,Threat,[]{return FMath::FRand();},Local.Y>=0,Pharmacology.active(SurvivalPharma::Effect::Beer) ? .72f : 1.f);
    TakeSurvivalDamage(Amount,true);
    if (!IsLocallyControlled()) ClientReceiveSurvivalDamage(Amount);
}

FString ASurvivalCharacter::InjuryStatus() const
{
    static const TCHAR* Names[]={TEXT("Ankle sprain"),TEXT("Broken leg"),TEXT("Infection"),TEXT("Contusion"),TEXT("Bleeding"),TEXT("Laceration"),TEXT("Concussion"),TEXT("Internal bleeding"),TEXT("Shock"),TEXT("Lung wound"),TEXT("Hypoxia"),TEXT("Hypotension"),TEXT("Broken arm")};
    static_assert(UE_ARRAY_COUNT(Names)==SurvivalInjury::Count);
    TArray<FString> Lines;
    static const TCHAR* Sites[]={TEXT("Head"),TEXT("Chest"),TEXT("Abdomen"),TEXT("Left arm"),TEXT("Right arm"),TEXT("Left leg"),TEXT("Right leg")};
    for (int32 I=0; I<SurvivalInjury::Count; ++I)
    {
        if (Injuries.seconds[I]<=0) continue;
        bool Localized=false;
        for (int32 S=0; S<SurvivalInjury::SiteCount; ++S)
        {
            if (Injuries.wounds[S][I]<=0) continue;
            Lines.Add(FString::Printf(TEXT("[%d] %s · %s (%ds)"),S+1,Sites[S],Names[I],FMath::CeilToInt(Injuries.wounds[S][I])));
            Localized=true;
        }
        if (!Localized) Lines.Add(FString::Printf(TEXT("%s (%ds)"),Names[I],FMath::CeilToInt(Injuries.seconds[I])));
    }
    if (Injuries.armSupport) Lines.Add(Injuries.armSupport==2 ? TEXT("Arm cast fitted") : TEXT("Arm splinted"));
    if (Injuries.support) Lines.Add(Injuries.support==2 ? TEXT("Cast fitted") : TEXT("Splinted"));
    using C=SurvivalInjury::Condition;
    if (Injuries.has(C::Sprain)||Injuries.has(C::Fracture)||Injuries.has(C::ArmFracture)) Lines.Add(TEXT("Support: splint or cast"));
    if (Injuries.has(C::Infection)) Lines.Add(TEXT("Treatment: antibiotics"));
    if (Injuries.has(C::Cut)||Injuries.has(C::Contusion)) Lines.Add(TEXT("Treatment: field dressing"));
    else if (Injuries.has(C::Bleeding)) Lines.Add(TEXT("Treatment: bandage"));
    if (Injuries.has(C::Lung)||Injuries.has(C::Shock)||Injuries.has(C::Concussion)||Injuries.has(C::Hypoxia)||
        Injuries.has(C::InternalBleed)||Injuries.has(C::Hypotension)) Lines.Add(TEXT("Treatment: trauma kit"));
    if (Injuries.blood<99.f) Lines.Add(FString::Printf(TEXT("Blood volume %.0f%%"),Injuries.blood));
    AppendPharmaceuticalStatus(Lines);
    return FString::Join(Lines,TEXT("\n"));
}

void ASurvivalCharacter::RestartDefense()
{
    UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}

void ASurvivalCharacter::UpdateVitals(float DeltaSeconds)
{
    if (HealthPoints <= 0)
    {
        return;
    }
    if (WaterIllness > 0)
    {
        const float SickTime = FMath::Min(DeltaSeconds, WaterIllness);
        WaterIllness -= SickTime;
        Vitals.Thirst = FMath::Max(0.f, Vitals.Thirst - SickTime * .52f);
        Vitals.Hunger = FMath::Max(-1.f, Vitals.Hunger - SickTime * .18f);
    }
    const bool bSprintAllowed = !MountedBike && !bWaterSwimming && bSprintHeld && Stance == EStance::Standing && Vitals.CanSprint()
        && !IsAimingSidearm() && !IsAimingRifle() && !bInventoryOpen;
    const bool bSprinting = bSprintAllowed && GetVelocity().SizeSquared2D() > FMath::Square(20.0);
    const auto* State = GetWorld()->GetGameState<ASurvivalWorldState>();
    const float Ambient = State ? static_cast<float>(State->GetAmbientTemperature(GetActorLocation())) : 14.f;
    const float Effort = static_cast<float>(FMath::Clamp(GetVelocity().Size2D() / WalkSpeed, 0.0, 1.5));
    const float EffectiveTemperature = Ambient - 6.0f * WetnessPercent / 100.0f;
    const int32 Damage = Vitals.Advance(DeltaSeconds, bSprinting, Effort, EffectiveTemperature,
        Progression.Effect(ETraining::Athletics)*(IsHungry() ? 1.18f : 1.f), Progression.Effect(ETraining::Recovery)*(IsHungry() ? .72f : 1.f),
        Progression.Effect(ETraining::Nutrition), Progression.Effect(ETraining::Hydration));
    Vitals.Stamina=FMath::Clamp(Vitals.Stamina+Pharmacology.staminaRate(bSprinting)*DeltaSeconds,0.f,100.f);
    if (Pharmacology.active(SurvivalPharma::Effect::Amphetamines)) Vitals.Thirst=FMath::Max(0.f,Vitals.Thirst-.05f*DeltaSeconds);
    using Effect=SurvivalPharma::Effect;
    const bool Vicodin=Pharmacology.active(Effect::Vicodin);
    if (Vicodin)
    {
        AnalgesicHealing+=Pharmacology.healthRecovery(DeltaSeconds);
        const int32 Whole=FMath::FloorToInt(AnalgesicHealing);
        HealthPoints=FMath::Min(SurvivalInjury::MaxHealth,HealthPoints+Whole);
        AnalgesicHealing-=Whole;
    }
    else AnalgesicHealing=0.f;
    if (bSprinting)
    {
        constexpr float PracticeInterval = 8.0f;
        SprintPracticeTime += DeltaSeconds;
        const int32 Practices = FMath::FloorToInt(SprintPracticeTime / PracticeInterval);
        SprintPracticeTime -= Practices * PracticeInterval;
        Progression.AwardPractice(ETraining::Athletics, Practices * 10);
        Progression.AwardPractice(ETraining::Recovery, Practices * 10);
        Progression.AwardXP(Practices * 10);
    }
    const bool Walking=!MountedBike && GetCharacterMovement()->IsMovingOnGround() && GetVelocity().SizeSquared2D()>400.;
    const int32 InjuryDamage=Injuries.advance(DeltaSeconds,Walking,Walking && bSprinting,[]{return FMath::FRand();},
        Pharmacology.active(Effect::Epinephrine),Vicodin,Pharmacology.active(Effect::Beer));
    Pharmacology.advance(DeltaSeconds);
    if (InjuryDamage) TakeSurvivalDamage(InjuryDamage);
    if (bSprinting && (Injuries.has(SurvivalInjury::Condition::ArmFracture) || Injuries.has(SurvivalInjury::Condition::Hypoxia)))
        Vitals.Stamina=FMath::Max(0.f,Vitals.Stamina-4.f*DeltaSeconds);
    const float NormalSpeed = bSprintAllowed && Vitals.CanSprint() ? SprintSpeed : WalkSpeed;
    GetCharacterMovement()->MaxWalkSpeed = bDevSpeedActive ? DevWalkSpeed : NormalSpeed*Pharmacology.mobility(Injuries.speed());
    GetCharacterMovement()->MaxWalkSpeedCrouched=(Stance==EStance::Prone ? ProneSpeed : CrouchSpeed)*Pharmacology.mobility(Injuries.speed());
    if (Damage > 0)
    {
        TakeSurvivalDamage(Damage);
    }
}

void ASurvivalCharacter::ToggleInventory()
{
    if (HealthPoints > 0)
    {
        SetInventoryOpen(!bInventoryOpen);
    }
}

void ASurvivalCharacter::SetInventoryOpen(bool bOpen)
{
    FieldDrawAt = -1.;
    ReleaseTrigger();
    if (bOpen) CancelReloadGesture();
    if (bInventoryOpen == bOpen)
    {
        return;
    }
    if (IsLocallyControlled()) Acoustics->Action(ESurvivalSound::Cloth);
    bInventoryOpen = bOpen;
    if (!bOpen) OpenStation.Reset();
    InspectWeapon(ESurvivalItem::None);
    ShowWeaponPortrait(false);
    bAimHeld = false;
    bSprintHeld = false;
    if (bOpen)
    {
        bBuildMode = false;
        SyncPack();
    }
    if (APlayerController* Player = Cast<APlayerController>(GetController()))
    {
        if (ASurvivalHUD* HUD = Cast<ASurvivalHUD>(Player->GetHUD()))
        {
            HUD->SetInventoryVisible(*this, bOpen);
        }
    }
    UpdateSidearmView();
}

int32 ASurvivalCharacter::GetItemCount(ESurvivalItem Item) const
{
    if (IsWorkshopItem(Item)) return Items.WorkshopStacks[WorkshopIndex(Item)];
    if (IsAttachmentItem(Item) || SurvivalItemHasQuality(Item))
    {
        // Parts exist only as pack cells, because each carries its own quality.
        int32 Count = 0;
        for (const FSurvivalPackCell& Cell : Pack)
        {
            Count += !Cell.IsEmpty() && Cell.Item == Item ? Cell.Count : 0;
        }
        return Count;
    }
    switch (Item)
    {
    case ESurvivalItem::PrimitiveBow: case ESurvivalItem::WoodenBow: case ESurvivalItem::CompoundBow:
    case ESurvivalItem::Crossbow: case ESurvivalItem::Knife:
    case ESurvivalItem::Sidearm:
    case ESurvivalItem::Rifle:
    {
        int32 Count = 0;
        for (const auto& Weapon : WeaponItems) Count += Weapon.Item == Item;
        return Count;
    }
    case ESurvivalItem::Food: return Items.Food;
    case ESurvivalItem::Water: return Items.Water;
    case ESurvivalItem::Bandage: return Items.Bandages;
    case ESurvivalItem::Timber: return Inventory.Timber;
    case ESurvivalItem::Stone: return Inventory.Stone;
    case ESurvivalItem::Cloth: return Items.Cloth;
    case ESurvivalItem::Rounds: return Items.Rounds;
    case ESurvivalItem::TimberDoor: return Items.TimberDoors;
    case ESurvivalItem::RifleRounds: return Items.RifleRounds;
    case ESurvivalItem::Arrows: return Items.Arrows;
    case ESurvivalItem::Bolts: return Items.Bolts;
    case ESurvivalItem::BuilderGuide: return Items.BuilderGuides;
    case ESurvivalItem::ScavengerNotes: return Items.ScavengerNotes;
    case ESurvivalItem::DressingSchematic: return Items.DressingSchematics;
    case ESurvivalItem::FieldDressing: return Items.FieldDressings;
    default: return 0;
    }
}

ESurvivalItem ASurvivalCharacter::TrainingBook(ETraining Entry)
{
    switch (Entry)
    {
    case ETraining::Construction: return ESurvivalItem::BuilderGuide;
    case ETraining::LootAppraisal: return ESurvivalItem::ScavengerNotes;
    case ETraining::Workbench: return ESurvivalItem::ToolManual;
    case ETraining::ChemistryStation: return ESurvivalItem::ScienceManual;
    case ETraining::Steelworking: return ESurvivalItem::SteelManual;
    case ETraining::FieldDressings: return ESurvivalItem::DressingSchematic;
    default: return ESurvivalItem::None;
    }
}

static bool ApplyCare(SurvivalInjury::State& State, ESurvivalItem Item)
{
    using namespace SurvivalInjury;
    switch (Item)
    {
    case ESurvivalItem::Splint: return State.treat(Care::Splint);
    case ESurvivalItem::Cast: return State.treat(Care::Cast);
    case ESurvivalItem::Antibiotics: return State.treat(Care::Antibiotics);
    case ESurvivalItem::TraumaKit: return State.treat(Care::TraumaKit);
    case ESurvivalItem::Bandage: return State.treat(Care::Bandage);
    case ESurvivalItem::FieldDressing: return State.treat(Care::Dressing);
    default: return false;
    }
}

bool ASurvivalCharacter::CanUseItem(ESurvivalItem Item, bool bFromBelt) const
{
    if (HealthPoints <= 0 || GetItemCount(Item) <= 0)
    {
        return false;
    }
    if (Consuming!=ESurvivalItem::None) return false;
    if (const auto* Load=FindAmmoLoad(Item))
    {
        const auto* Current=FindAmmoLoad(ActiveAmmo());
        const int32 Loaded=GetAmmo()+GetRifleAmmo();
        return !bFromBelt && (IsSidearmSelected() || IsRifleSelected()) && !IsReloading() && !IsRifleReloading() &&
            Current && Current->Family==Load->Family && Current->Item!=Item &&
            (!Loaded || HasRoomForExchange({},Current->Item,Loaded));
    }
    if (IsPharmaceuticalOrRecreational(Item))
        return !Pharmacology.active(static_cast<SurvivalPharma::Effect>(int(Item)-int(ESurvivalItem::Epinephrine)));
    auto Preview=Injuries;
    if (ApplyCare(Preview,Item)) return true;
    if (Item==ESurvivalItem::SolarKit || Item==ESurvivalItem::GeneratorKit) return false;
    if (ASurvivalStation::IsKit(Item)) return bFromBelt && !bInventoryOpen && !bFieldRequestPending && !HasOpenContainer();
    switch (Item)
    {
    case ESurvivalItem::ToolManual: return Progression.CanReadGuide(ETraining::Workbench);
    case ESurvivalItem::ScienceManual: return Progression.CanReadGuide(ETraining::ChemistryStation);
    case ESurvivalItem::SteelManual: return Progression.CanReadGuide(ETraining::Steelworking);
    case ESurvivalItem::FiberShirt: case ESurvivalItem::FiberPants: return !bFieldRequestPending;
    case ESurvivalItem::StrainedWater: case ESurvivalItem::RawWater: return Vitals.Thirst < FSurvivalVitals::Max;
    case ESurvivalItem::RoastGame: case ESurvivalItem::GameStew:
    case ESurvivalItem::GrilledMeal: case ESurvivalItem::OvenMeal:
    case ESurvivalItem::Food: return Vitals.Hunger < FSurvivalVitals::Max;
    case ESurvivalItem::EmptyBottle:
    {
        const FSurvivalIngredient Bottle{Item, 1};
        const TConstArrayView<FSurvivalIngredient> FromPack(&Bottle, bFromBelt ? 0 : 1);
        return bTouchingWater && !bHeadUnderwater && HasRoomForExchange(FromPack, ESurvivalItem::RawWater, 1);
    }
    case ESurvivalItem::Water: return Vitals.Thirst < FSurvivalVitals::Max;
    case ESurvivalItem::Bandage:
    case ESurvivalItem::FieldDressing: return HealthPoints < 100;
    case ESurvivalItem::BuilderGuide: return Progression.CanReadGuide(ETraining::Construction);
    case ESurvivalItem::ScavengerNotes: return Progression.CanReadGuide(ETraining::LootAppraisal);
    case ESurvivalItem::DressingSchematic: return Progression.CanReadGuide(ETraining::FieldDressings);
    default: return false;
    }
}

void ASurvivalCharacter::UseItem(ESurvivalItem Item, int32 BeltSlot)
{
    const bool bFromBelt = BeltSlot != INDEX_NONE;
    if (bFromBelt && (BeltSlot < 0 || BeltSlot >= HotbarSize || Toolbelt[BeltSlot].Item != Item || Toolbelt[BeltSlot].Count <= 0))
        return;
    if (!CanUseItem(Item, bFromBelt)) return;
    if (FindAmmoLoad(Item))
    {
        SetWeaponLoad(Item);
        return;
    }
    if (ASurvivalStation::IsKit(Item))
    {
        PlaceKit(Item);
        return;
    }
    if (bFromBelt && --Toolbelt[BeltSlot].Count == 0) Toolbelt[BeltSlot] = {};
    if (IsPharmaceuticalOrRecreational(Item))
    {
        ChangeItemCount(Item,-1);
        BeginConsumption(Item);
        return;
    }
    ApplyCare(Injuries,Item);
    switch (Item)
    {
    case ESurvivalItem::Splint: case ESurvivalItem::Cast: case ESurvivalItem::Antibiotics: case ESurvivalItem::TraumaKit:
        ChangeItemCount(Item,-1);
        Progression.AwardPractice(ETraining::Medicine,5);
        break;
    case ESurvivalItem::FiberShirt: case ESurvivalItem::FiberPants:
        PendingFieldItem = Item;
        bFieldRequestPending = true;
        ChangeItemCount(Item, -1);
        SyncPack();
        ServerWearFiber(static_cast<uint8>(Item));
        break;
    case ESurvivalItem::ToolManual: case ESurvivalItem::ScienceManual: case ESurvivalItem::SteelManual:
        ChangeItemCount(Item, -1);
        Acoustics->Action(ESurvivalSound::Cloth);
        Progression.ReadGuide(Item == ESurvivalItem::ToolManual ? ETraining::Workbench :
            Item == ESurvivalItem::ScienceManual ? ETraining::ChemistryStation : ETraining::Steelworking);
        break;
    case ESurvivalItem::RoastGame: case ESurvivalItem::GameStew:
    case ESurvivalItem::GrilledMeal: case ESurvivalItem::OvenMeal:
        Acoustics->Action(ESurvivalSound::Eat);
        ChangeItemCount(Item, -1);
        Vitals.Hunger = FMath::Min(FSurvivalVitals::Max, Vitals.Hunger + (Item == ESurvivalItem::RoastGame ? 26.f : Item == ESurvivalItem::GameStew ? 65.f : 54.f));
        break;
    case ESurvivalItem::Food:
        Acoustics->Action(ESurvivalSound::Eat);
        --Items.Food;
        Progression.AwardPractice(ETraining::Nutrition, FMath::FloorToInt(FMath::Min(34.0f, FSurvivalVitals::Max - Vitals.Hunger)));
        Vitals.Hunger = FMath::Min(FSurvivalVitals::Max, Vitals.Hunger + 34.0f);
        break;
    case ESurvivalItem::EmptyBottle:
        Acoustics->Action(ESurvivalSound::Splash);
        ChangeItemCount(Item, -1);
        SyncPack();
        ChangeItemCount(ESurvivalItem::RawWater, 1);
        SyncPack();
        break;
    case ESurvivalItem::StrainedWater:
    case ESurvivalItem::RawWater:
    case ESurvivalItem::Water:
    {
        ChangeItemCount(Item, -1);
        // Drinking still works with a full pack. Return the bottle when there is room after the drink.
        SyncPack();
        if (bFromBelt && Toolbelt[BeltSlot].IsEmpty())
        {
            ChangeItemCount(ESurvivalItem::EmptyBottle, 1);
            Toolbelt[BeltSlot] = {ESurvivalItem::EmptyBottle, 1};
        }
        else if (HasRoomForExchange({}, ESurvivalItem::EmptyBottle, 1))
        {
            ChangeItemCount(ESurvivalItem::EmptyBottle, 1);
            SyncPack();
        }
        Progression.AwardPractice(ETraining::Hydration, FMath::FloorToInt(FMath::Min(42.0f, FSurvivalVitals::Max - Vitals.Thirst)));
        DrinkFieldWater(Item);
        break;
    }
    case ESurvivalItem::Bandage:
    case ESurvivalItem::FieldDressing:
    {
        ChangeItemCount(Item, -1);
        Acoustics->Action(ESurvivalSound::Cloth);
        const float BaseHeal = Item == ESurvivalItem::Bandage ? 30.0f : 55.0f;
        const int32 Healed = FMath::Min(100 - HealthPoints, FMath::RoundToInt(BaseHeal * Progression.Effect(ETraining::Medicine)));
        HealthPoints += Healed;
        Progression.AwardPractice(ETraining::Medicine, Healed);
        break;
    }
    case ESurvivalItem::BuilderGuide:
        Acoustics->Action(ESurvivalSound::Cloth);
        --Items.BuilderGuides;
        Progression.ReadGuide(ETraining::Construction);
        break;
    case ESurvivalItem::ScavengerNotes:
        Acoustics->Action(ESurvivalSound::Cloth);
        --Items.ScavengerNotes;
        Progression.ReadGuide(ETraining::LootAppraisal);
        break;
    case ESurvivalItem::DressingSchematic:
        Acoustics->Action(ESurvivalSound::Cloth);
        --Items.DressingSchematics;
        Progression.ReadGuide(ETraining::FieldDressings);
        break;
    default:
        break;
    }
}

void ASurvivalCharacter::SetSelectedPackSlot(int32 Slot)
{
    if (Pack.IsValidIndex(Slot) && !Pack[Slot].IsEmpty())
    {
        SelectedPackSlot = Slot;
        SelectedInventoryItem = Pack[Slot].Item;
        SelectedWeaponId = Pack[Slot].WeaponId;
    }
}

bool ASurvivalCharacter::MoveMenuItem(bool bFromBelt, int32 From, bool bToBelt, int32 To)
{
    if (!bInventoryOpen || HealthPoints <= 0 || From < 0 || From >= (bFromBelt ? HotbarSize : Pack.Num())
        || To < 0 || To >= (bToBelt ? HotbarSize : Pack.Num()))
    {
        return false;
    }
    if (!bFromBelt && !bToBelt)
    {
        return MovePackStack(From, To, false);
    }
    FSurvivalPackCell& Source = bFromBelt ? Toolbelt[From] : Pack[From];
    FSurvivalPackCell& Target = bToBelt ? Toolbelt[To] : Pack[To];
    if (Source.IsEmpty() || &Source == &Target ||
        (bToBelt && !CanQuickSlot(Source.Item)) ||
        (bFromBelt && !bToBelt && !Target.IsEmpty() && !CanQuickSlot(Target.Item)))
    {
        return false;
    }
    const int32 PreviousWeaponId = Toolbelt[ActiveHotbarSlot].WeaponId;
    Swap(Source, Target);
    if (bToBelt)
    {
        ActiveHotbarSlot = To;
        SelectToolbeltItem(To);
    }
    else
    {
        SetSelectedPackSlot(To);
    }
    CancelWeaponReloadOnSwitch(PreviousWeaponId);
    UpdateSidearmView();
    return true;
}

bool ASurvivalCharacter::MovePackStack(int32 From, int32 To, bool bHalf)
{
    if (!bInventoryOpen || HealthPoints <= 0 || From == To || !Pack.IsValidIndex(From) || !Pack.IsValidIndex(To)
        || Pack[From].IsEmpty())
    {
        return false;
    }
    FSurvivalPackCell& Source = Pack[From];
    FSurvivalPackCell& Target = Pack[To];
    const int32 Limit = Source.GearIndex == INDEX_NONE ? SurvivalItemMaxStack(Source.Item) : MAX_int32;
    int32 Moved = bHalf ? (Source.Count + 1) / 2 : Source.Count;
    if (Target.IsEmpty())
    {
        Target = Source;
        Target.Count = Moved;
    }
    else if (Target.Item == Source.Item && Target.GearIndex == Source.GearIndex && Target.Quality==Source.Quality && Target.Dye==Source.Dye && Limit > 1)
    {
        Moved = FMath::Min(Moved, Limit - Target.Count);
        if (Moved <= 0)
        {
            return false;
        }
        Target.Count += Moved;
    }
    else if (!bHalf)
    {
        Swap(Source, Target);
        SetSelectedPackSlot(To);
        return true;
    }
    else
    {
        return false;
    }
    Source.Count -= Moved;
    if (Source.Count <= 0)
    {
        Source = FSurvivalPackCell();
    }
    SetSelectedPackSlot(To);
    return true;
}

bool ASurvivalCharacter::CanModifyRifle() const
{
    return bInventoryOpen && HealthPoints > 0 && bHasRifle && !IsRifleReloading();
}

bool ASurvivalCharacter::SwapWeaponPart(int32 PackSlot)
{
    if (!CanInspectWeapon(InspectedWeapon) || !WeaponItems.IsValidIndex(InspectedWeaponId) || !Pack.IsValidIndex(PackSlot) || Pack[PackSlot].IsEmpty())
    {
        return false;
    }
    FSurvivalPackCell& Cell = Pack[PackSlot];
    const int32 Slot = FSurvivalWeaponAssembly::PartIndex(Cell.Item, InspectedWeapon);
    if (Slot == INDEX_NONE)
    {
        return false;
    }
    // The removed part takes the cell the new part came from.
    FSurvivalWeaponAssembly& Assembly = WeaponItems[InspectedWeaponId].Assembly;
    Cell.Quality = Assembly.SwapPart(Slot, Cell.Quality);
    if (Cell.Quality == 0) Cell = {};
    RefreshAttachments();
    SetSelectedPackSlot(PackSlot);
    return true;
}

bool ASurvivalCharacter::RemoveWeaponPart(int32 PartSlot)
{
    if (!CanInspectWeapon(InspectedWeapon) || !WeaponItems.IsValidIndex(InspectedWeaponId) ||
        PartSlot < 0 || PartSlot >= FSurvivalWeaponAssembly::SlotsFor(InspectedWeapon))
        return false;

    FSurvivalWeaponAssembly& Assembly = WeaponItems[InspectedWeaponId].Assembly;
    if (Assembly.GetPartQuality(PartSlot) == 0) return false;
    const int32 Cell = FindFreePackCell();
    if (Cell == INDEX_NONE) return false;
    Pack[Cell] = {static_cast<ESurvivalItem>(static_cast<int32>(FSurvivalWeaponAssembly::FirstPart(InspectedWeapon)) + PartSlot),
        1, Assembly.SwapPart(PartSlot, 0)};
    RefreshAttachments();
    return true;
}

int32 ASurvivalCharacter::FindFreePackCell()
{
    for (int32 Index = 0; Index < Pack.Num(); ++Index)
    {
        if (Pack[Index].IsEmpty())
        {
            return Index;
        }
    }
    if (Pack.Num() + PackRowWidth <= MaxPackCells)
    {
        const int32 First = Pack.Num();
        Pack.AddDefaulted(PackRowWidth);
        return First;
    }
    return INDEX_NONE;
}

void ASurvivalCharacter::AddToPack(ESurvivalItem Item, int32 Amount, int32 Quality)
{
    const int32 Limit = SurvivalItemMaxStack(Item);
    for (FSurvivalPackCell& Cell : Pack)
    {
        if (Amount > 0 && !Cell.IsEmpty() && Cell.Item == Item && Cell.Count < Limit)
        {
            const int32 Added = FMath::Min(Limit - Cell.Count, Amount);
            Cell.Count += Added;
            Amount -= Added;
        }
    }
    while (Amount > 0)
    {
        const int32 Index = FindFreePackCell();
        if (Index == INDEX_NONE)
        {
            return;
        }
        const int32 Added = FMath::Min(Limit, Amount);
        FSurvivalPackCell& Cell = Pack[Index];
        Cell.Item = Item;
        Cell.Count = Added;
        Cell.Quality = Quality;
        Amount -= Added;
    }
}

void ASurvivalCharacter::RemoveFromPack(ESurvivalItem Item, int32 Amount)
{
    for (int32 Index = Pack.Num() - 1; Index >= 0 && Amount > 0; --Index)
    {
        FSurvivalPackCell& Cell = Pack[Index];
        if (Cell.IsEmpty() || Cell.Item != Item)
        {
            continue;
        }
        const int32 Removed = FMath::Min(Cell.Count, Amount);
        Cell.Count -= Removed;
        Amount -= Removed;
        if (Cell.Count <= 0)
        {
            Cell = FSurvivalPackCell();
        }
    }
}

// Carried totals stay the source of truth for plain items, because building, crafting and ammo all spend them directly.
// The pack only decides where those totals sit: new items top up partial stacks first, spending empties the last stack.
void ASurvivalCharacter::SyncPack()
{
    while (!PendingLootItems.IsEmpty())
    {
        const int32 Slot = FindFreePackCell();
        if (Slot == INDEX_NONE) break;
        Pack[Slot] = PendingLootItems.Pop();
    }
    // OwnedGear includes worn garments. Only spare copies occupy backpack cells.
    TMap<FIntVector,int32> Remaining;
    for (FIntVector Garment : OwnedGear) ++Remaining.FindOrAdd(Garment);
    for (FIntVector Garment : WornGear)
        if (auto* Copies=Remaining.Find(Garment)) --*Copies;
    for (auto& Cell : Pack)
    {
        if (Cell.GearIndex==INDEX_NONE) continue;
        int32& Copies=Remaining.FindOrAdd(FIntVector(Cell.GearIndex,Cell.Quality,Cell.Dye));
        Cell.Count=FMath::Min(Cell.Count,Copies);
        Copies-=Cell.Count;
        if (!Cell.Count) Cell={};
    }
    for (const auto& Entry : Remaining)
    {
        if (Entry.Value<=0) continue;
        const FIntVector Garment=Entry.Key;
        auto* Existing=Pack.FindByPredicate([Garment](const auto& Cell){
            return Cell.GearIndex==Garment.X && Cell.Quality==Garment.Y && Cell.Dye==Garment.Z;
        });
        if (Existing) Existing->Count+=Entry.Value;
        else
        {
            const int32 Slot=FindFreePackCell();
            if (Slot==INDEX_NONE) break;
            Pack[Slot]={ESurvivalItem::None,Entry.Value,Garment.Y,Garment.X,INDEX_NONE,Garment.Z};
        }
    }
    for (auto It = PendingGearTargets.CreateIterator(); It; ++It)
    {
        if (!Pack.IsValidIndex(It.Value()) || !Pack[It.Value()].IsEmpty())
        {
            It.RemoveCurrent();
            continue;
        }
        FSurvivalPackCell* Source = Pack.FindByPredicate([Id = It.Key()](const auto& Cell){ return Cell.GearIndex == Id; });
        if (!Source) continue;
        Pack[It.Value()] = *Source;
        Pack[It.Value()].Count = 1;
        if (--Source->Count == 0) *Source = {};
        It.RemoveCurrent();
    }
    for (const auto Weapon : {ESurvivalItem::Rifle, ESurvivalItem::Sidearm})
    {
        auto& SpareParts = Weapon == ESurvivalItem::Rifle ? Items.RifleParts : Items.SidearmParts;
        for (int32 Slot = 0; Slot < FSurvivalWeaponAssembly::PartCount; ++Slot)
        {
            const auto Part = static_cast<ESurvivalItem>(static_cast<int32>(FSurvivalWeaponAssembly::FirstPart(Weapon)) + Slot);
            while (SpareParts[Slot] > 0)
            {
                const int32 Index = FindFreePackCell();
                if (Index == INDEX_NONE) break;
                Pack[Index] = {Part, 1, FSurvivalWeaponAssembly::SpareQuality(Slot)};
                --SpareParts[Slot];
            }
        }
    }
    for (int32 Index = 0; Index < static_cast<int32>(ESurvivalItem::Count); ++Index)
    {
        const ESurvivalItem Item = static_cast<ESurvivalItem>(Index);
        if (Item == ESurvivalItem::None || IsAttachmentItem(Item) || SurvivalItemHasQuality(Item) || IsWeaponItem(Item))
        {
            continue;
        }
        int32 InPack = 0;
        for (const FSurvivalPackCell& Cell : Pack)
        {
            InPack += !Cell.IsEmpty() && Cell.Item == Item ? Cell.Count : 0;
        }
        const int32 Total = GetItemCount(Item);
        int32 OnBelt = 0;
        for (const FSurvivalPackCell& Cell : Toolbelt)
            if (Cell.Item == Item) OnBelt += Cell.Count;
        int32 Excess = FMath::Max(0, OnBelt - Total);
        for (FSurvivalPackCell& Cell : Toolbelt)
        {
            if (Excess == 0) break;
            if (Cell.Item != Item) continue;
            const int32 Removed = FMath::Min(Cell.Count, Excess);
            Cell.Count -= Removed;
            OnBelt -= Removed;
            Excess -= Removed;
            if (Cell.Count == 0) Cell = {};
        }
        const int32 PackTotal = Total - OnBelt;
        if (InPack < PackTotal)
        {
            AddToPack(Item, PackTotal - InPack, 0);
        }
        else if (InPack > PackTotal)
        {
            RemoveFromPack(Item, InPack - PackTotal);
        }
    }
    // Keep whole units pending when the pack is full, and retain fractional fifths across scraps.
    for (auto It = ScrapRemainders.CreateIterator(); It; ++It)
    {
        if (It.Value() < 5) continue;
        int32 Units = FMath::Min(It.Value() / 5, SurvivalItemMaxStack(It.Key()));
        while (Units > 0 && !HasRoomForExchange({}, It.Key(), Units)) Units /= 2;
        if (Units == 0) continue;
        ChangeItemCount(It.Key(), Units);
        AddToPack(It.Key(), Units, 0);
        It.Value() -= 5 * Units;
        if (It.Value() == 0) It.RemoveCurrent();
    }
    while (Pack.Num() > PackSize)
    {
        bool bEmptyRow = true;
        for (int32 Index = Pack.Num() - PackRowWidth; Index < Pack.Num(); ++Index)
        {
            bEmptyRow = bEmptyRow && Pack[Index].IsEmpty();
        }
        if (!bEmptyRow)
        {
            break;
        }
        Pack.SetNum(Pack.Num() - PackRowWidth);
    }
    if (!Pack.IsValidIndex(SelectedPackSlot) || Pack[SelectedPackSlot].IsEmpty())
    {
        SelectedPackSlot = INDEX_NONE;
    }
}

void ASurvivalCharacter::UseToolbeltSlot(int32 Slot)
{
    if (Slot >= 0 && Slot < HotbarSize) UseItem(Toolbelt[Slot].Item, Slot);
}

void ASurvivalCharacter::ChooseHotbarSlot(int32 Slot)
{
    if (Slot < 0 || Slot >= HotbarSize || HealthPoints <= 0)
    {
        return;
    }
    if (bInventoryOpen && Pack.IsValidIndex(SelectedPackSlot) && CanQuickSlot(Pack[SelectedPackSlot].Item))
    {
        MoveMenuItem(false, SelectedPackSlot, true, Slot);
        return;
    }
    const int32 PreviousWeaponId = Toolbelt[ActiveHotbarSlot].WeaponId;
    if (Slot != ActiveHotbarSlot) bSawHeld = false;
    if (Slot!=ActiveHotbarSlot && IsLocallyControlled()) Acoustics->Action(ESurvivalSound::Gear);
    ActiveHotbarSlot = Slot;
    CancelWeaponReloadOnSwitch(PreviousWeaponId);
    UpdateSidearmView();
}

bool ASurvivalCharacter::HasRoomForExchange(TConstArrayView<FSurvivalIngredient> Ingredients,
    ESurvivalItem Output, int32 Quantity, bool bBatchCosts) const
{
    int32 Slots = MaxPackCells - Pack.Num() - PendingLootItems.Num();
    const int32 StackSize = SurvivalItemMaxStack(Output);
    int32 Partial = 0;
    for (const auto& Cell : Pack)
    {
        if (Cell.IsEmpty()) ++Slots;
        else if (Cell.Item == Output) Partial += StackSize - Cell.Count;
    }
    if (Partial + FMath::Max(0, Slots) * StackSize >= Quantity) return true;

    // SyncPack spends pack stacks from the end before using items on the toolbelt.
    for (const auto& Ingredient : Ingredients)
    {
        int32 Spent = bBatchCosts ? Ingredient.Count : Ingredient.Count * Quantity;
        for (int32 Index = Pack.Num() - 1; Index >= 0 && Spent > 0; --Index)
        {
            const auto& Cell = Pack[Index];
            if (Cell.Item != Ingredient.Item || Cell.IsEmpty()) continue;
            if (Cell.Count <= Spent) ++Slots;
            Spent -= Cell.Count;
        }
    }
    return Partial + FMath::Max(0, Slots) * StackSize >= Quantity;
}

bool ASurvivalCharacter::CanCraftRecipe(int32 RecipeIndex, int32 Quantity) const
{
    const TConstArrayView<FSurvivalRecipe> Recipes = GetSurvivalRecipes();
    if (!bInventoryOpen || HealthPoints <= 0 || !Recipes.IsValidIndex(RecipeIndex) || Quantity < 1 || Quantity > 99)
    {
        return false;
    }
    const FSurvivalRecipe& Recipe = Recipes[RecipeIndex];
    if (Recipe.Station != ESurvivalItem::None && (!StationInReach() || OpenStation->Kind() != Recipe.Station ||
        (Recipe.Module != ESurvivalItem::None && !OpenStation->Installed(Recipe.Module)))) return false;
    if (Recipe.RequiredTool != ESurvivalItem::None && GetItemCount(Recipe.RequiredTool) < 1) return false;
    if (Recipe.RequiredTraining != ETraining::Count && Progression.Rank(Recipe.RequiredTraining) == 0)
    {
        return false;
    }
    for (const FSurvivalIngredient& Ingredient : Recipe.Ingredients)
    {
        if (GetItemCount(Ingredient.Item) < IngredientCost(Recipe, Ingredient, Quantity))
        {
            return false;
        }
    }
    TArray<FSurvivalIngredient> Batch;
    for (const auto& Entry : Recipe.Ingredients) Batch.Add({Entry.Item, IngredientCost(Recipe, Entry, Quantity)});
    return HasRoomForExchange(Batch, Recipe.Output, Quantity, true);
}

void ASurvivalCharacter::CraftRecipe(int32 RecipeIndex, int32 Quantity)
{
    if (!CanCraftRecipe(RecipeIndex, Quantity))
    {
        return;
    }
    const FSurvivalRecipe& Recipe = GetSurvivalRecipes()[RecipeIndex];
    Acoustics->Action(ESurvivalSound::Build);
    for (const FSurvivalIngredient& Ingredient : Recipe.Ingredients)
    {
        ChangeItemCount(Ingredient.Item, -IngredientCost(Recipe, Ingredient, Quantity));
    }
    SyncPack();
    if (IsWeaponItem(Recipe.Output))
    {
        const bool bKnife = Recipe.Output == ESurvivalItem::Knife;
        const auto Skill = bKnife ? ETraining::WeaponCraft : ETraining::BasicCraft;
        const int32 MaxRank = GetTrainingInfo(Skill).MaxRank;
        for (int32 Index = 0; Index < Quantity; ++Index)
        {
            FSurvivalLootSlot Made;
            Made.ItemId = static_cast<uint8>(Recipe.Output);
            Made.Count = 1;
            Made.Quality = 1 + (FSurvivalWeaponAssembly::MaxQuality - 1) * Progression.Rank(Skill) / MaxRank;
            StoreInventoryLoot(MakeArrayView(&Made, 1), INDEX_NONE, false);
            if (bKnife) Progression.AwardPractice(Skill, 4);
        }
    }
    else ChangeItemCount(Recipe.Output, Quantity);
    SyncPack();
    Progression.AwardPractice(ETraining::BasicCraft, 4 * Quantity);
    Progression.AwardXP(4 * Quantity);
}

void ASurvivalCharacter::ChangeItemCount(ESurvivalItem Item, int32 Delta)
{
    if (IsWorkshopItem(Item))
    {
        Items.WorkshopStacks[WorkshopIndex(Item)] += Delta;
        return;
    }
    switch (Item)
    {
    case ESurvivalItem::Food: Items.Food += Delta; break;
    case ESurvivalItem::Water: Items.Water += Delta; break;
    case ESurvivalItem::Bandage: Items.Bandages += Delta; break;
    case ESurvivalItem::FieldDressing: Items.FieldDressings += Delta; break;
    case ESurvivalItem::Timber: Inventory.Timber += Delta; break;
    case ESurvivalItem::Stone: Inventory.Stone += Delta; break;
    case ESurvivalItem::Cloth: Items.Cloth += Delta; break;
    case ESurvivalItem::Rounds: Items.Rounds += Delta; break;
    case ESurvivalItem::RifleRounds: Items.RifleRounds += Delta; break;
    case ESurvivalItem::Arrows: Items.Arrows += Delta; break;
    case ESurvivalItem::Bolts: Items.Bolts += Delta; break;
    case ESurvivalItem::BuilderGuide: Items.BuilderGuides += Delta; break;
    case ESurvivalItem::ScavengerNotes: Items.ScavengerNotes += Delta; break;
    case ESurvivalItem::DressingSchematic: Items.DressingSchematics += Delta; break;
    case ESurvivalItem::TimberDoor: Items.TimberDoors += Delta; break;
    default: checkNoEntry(); break;
    }
}

void ASurvivalCharacter::ToggleBuildMode()
{
    CancelReloadGesture();
    if (MountedBike) return;
    SetInventoryOpen(false);
    bBuildMode = HealthPoints > 0 && !bBuildMode;
    UpdateSidearmView();
}

void ASurvivalCharacter::RotatePiece()
{
    if (HasOpenContainer())
    {
        TakeContainerLoot();
        return;
    }
    if (bBuildMode)
    {
        QuarterTurns = (QuarterTurns + 1) % 4;
    }
    else if (CanChooseLoad() && GetAimCamera().GetForwardVector().Z <= -.70710678)
    {
        WheelWeaponId = GetToolbeltWeaponId(ActiveHotbarSlot);
        WheelOpensAt = GetWorld()->GetRealTimeSeconds() + .22;
    }
    else ReloadHeldFirearm();
}

void ASurvivalCharacter::NextPiece()
{
    if (bBuildMode)
    {
        SelectedPiece = (SelectedPiece + 1) % GetPlayerBuildPieces().Num();
    }
    else if (!bInventoryOpen)
    {
        ChooseHotbarSlot((ActiveHotbarSlot + 1) % HotbarSize);
    }
}

void ASurvivalCharacter::PreviousPiece()
{
    if (bBuildMode)
    {
        const int32 Count = GetPlayerBuildPieces().Num();
        SelectedPiece = (SelectedPiece + Count - 1) % Count;
    }
    else if (!bInventoryOpen)
    {
        ChooseHotbarSlot((ActiveHotbarSlot + HotbarSize - 1) % HotbarSize);
    }
}

bool ASurvivalCharacter::HasSupport(const FSurvivalBuildPlacement& Placement) const
{
    const ASurvivalGameMode* GameMode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    return GameMode ? GameMode->CanSupport(Placement) : !HasAuthority();
}

bool ASurvivalCharacter::IsFootprintClear(const FSurvivalBuildPlacement& Placement, bool bPlanning) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildOverlap), false);
    if (bPlanning)
    {
        Query.AddIgnoredActor(this);
    }

    if (const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
        Mode && Mode->HasReservedCellConflict(Placement, bPlanning))
    {
        return false;
    }
    const auto IsClear = [&](const FBox& Box)
    {
        // Inset the query so touching faces and a door resting in its frame remain valid.
        const FCollisionShape Shape = FCollisionShape::MakeBox(Box.GetExtent() - FVector(0.5));
        const FVector Center = Placement.WorldCenter(Box);
        return !GetWorld()->OverlapBlockingTestByChannel(Center, Placement.Rotation, ECC_Pawn, Shape, Query)
            && (!bPlanning || !GetWorld()->OverlapBlockingTestByChannel(
                Center, Placement.Rotation, ECC_GameTraceChannel1, Shape, Query));
    };
    for (const FBox& Box : Placement.GetPiece().Boxes)
    {
        if (!IsClear(Box))
        {
            return false;
        }
    }
    return true;
}

TOptional<FSurvivalBuildPlacement> ASurvivalCharacter::FindPlacement() const
{
    FHitResult Hit;
    const bool bPlanHit = FindPlanAimHit(BuildReach, Hit);
    if (!bPlanHit && !FindWorldAimHit(BuildReach, Hit))
    {
        return {};
    }

    return PlacementAt(Hit, bPlanHit, GetSelectedPiece(), QuarterTurns, GetAimCamera().GetComponentLocation());
}

TOptional<FSurvivalBuildPlacement> ASurvivalCharacter::PlacementAt(const FHitResult& Hit, bool bPlanHit,
    int32 Piece, int32 Turns, const FVector& Eye) const
{
    const FSurvivalBuildPlacement* Source = nullptr;
    if (ASurvivalBuildChunk* Chunk = Cast<ASurvivalBuildChunk>(Hit.GetActor()))
    {
        if (bPlanHit)
        {
            Source = Chunk->GetPlanTarget(Hit).GetPlan();
        }
        else if (const FSurvivalFinishedPiece* Finished = Chunk->FindFinished(Hit))
        {
            Source = &Finished->Placement;
        }
    }

    FSurvivalBuildPlacement Placement;
    Placement.Base = FVector(FMath::GridSnap(Hit.ImpactPoint.X, FSurvivalBuildPlacement::GridSize),
        FMath::GridSnap(Hit.ImpactPoint.Y, FSurvivalBuildPlacement::GridSize), Hit.ImpactPoint.Z);
    Placement.Rotation = FRotator(0, Turns * 90.0, 0).Quaternion();
    Placement.PieceIndex = Piece;
    FVector ReachPoint = Hit.ImpactPoint;
    if (Source)
    {
        const FVector TowardViewer = Eye - Hit.ImpactPoint;
        if (!Placement.SnapTo(*Source, Hit.ImpactPoint, Hit.ImpactNormal, TowardViewer))
        {
            return {};
        }
    }
    else
    {
        if (Hit.ImpactNormal.Z < 0.95)
        {
            return {};
        }
        ReachPoint = Placement.Base + FVector(0, 0, SupportTolerance + 2.0);
    }

    Placement.AlignFrameEdge(Hit.ImpactPoint);
    const bool bPlannedSupport = bPlanHit && Source && Placement.SupportCostFrom(*Source) >= 0;
    Placement.bClear = HasReachTo(ReachPoint, BuildReach) && IsFootprintClear(Placement, true)
        && (bPlannedSupport || HasSupport(Placement));
    return TOptional<FSurvivalBuildPlacement>(Placement);
}

bool ASurvivalCharacter::CanFinish(const FSurvivalBuildPlacement& Placement) const
{
    return HasSupport(Placement) && IsFootprintClear(Placement, false);
}

void ASurvivalCharacter::PlacePlan()
{
    if (bBuildMode)
    {
        if (!HasAuthority())
        {
            FHitResult Hit;
            const bool bPlan = FindPlanAimHit(BuildReach, Hit);
            if (bPlan || FindWorldAimHit(BuildReach, Hit))
                ServerQueuePlan(GetSelectedPiece(), QuarterTurns, bPlan, FVector_NetQuantize10(Hit.ImpactPoint));
            return;
        }
        const TOptional<FSurvivalBuildPlacement> Placement = FindPlacement();
        ASurvivalGameMode* GameMode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
        if (Placement.IsSet() && Placement->bClear && GameMode)
        {
            GameMode->AddPlan(*Placement);
        }
    }
}

void ASurvivalCharacter::RemovePlan()
{
    if (HealthPoints <= 0 || bInventoryOpen)
    {
        return;
    }
    if (ASurvivalGameMode* GameMode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
    {
        GameMode->RemovePlan(FindPlan());
    }
    else
    {
        FHitResult Hit;
        const auto Target = FindPlan();
        if (const auto* Plan = Target.GetPlan(); Plan && FindPlanAimHit(InteractReach, Hit))
            ServerActOnPlan(Target.Chunk, Target.PlanIndex, *Plan, FVector_NetQuantize10(Hit.ImpactPoint), false);
    }
}

void ASurvivalCharacter::Dismantle()
{
    FHitResult Hit;
    if (!bBuildMode || HealthPoints <= 0 || !FindWorldAimHit(InteractReach, Hit)
        || !HasReachTo(Hit.ImpactPoint, InteractReach))
    {
        return;
    }
    if (ASurvivalBuildChunk* Chunk = Cast<ASurvivalBuildChunk>(Hit.GetActor()))
    {
        if (const FSurvivalFinishedPiece* Piece = Chunk->FindFinished(Hit))
        {
            Chunk->DamageFinished(Hit, Piece->Health);
        }
    }
}

void ASurvivalCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, bHordeWarning, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, NightHordeCount, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, FleetPouch, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, ScooterPouch, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, PouchCharge, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, WireStart, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, CarriedBikeParts, COND_OwnerOnly);
    DOREPLIFETIME(ASurvivalCharacter, MountedBike);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, OwnedGear, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, LootGameStage, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, VisibleFieldTool, COND_SkipOwner);
    DOREPLIFETIME(ASurvivalCharacter, WornGear);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, FearPercent, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, OxygenPercent, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ASurvivalCharacter, WetnessPercent, COND_OwnerOnly);
}

bool ASurvivalCharacter::HasSpareGarment(FIntVector Garment) const
{
    int32 Count=WornGear.Contains(Garment) ? -1 : 0;
    for (const FIntVector& Owned : OwnedGear)
        if (Owned==Garment && ++Count>0) return true;
    return false;
}

int32 ASurvivalCharacter::GearCount(int32 Index) const
{
    int32 Count = 0;
    for (FIntVector Garment : OwnedGear) Count += (Garment.X == Index);
    return Count;
}

void ASurvivalCharacter::ServerSetGearEquipped_Implementation(int32 Index, bool bEquip, int32 Quality, int32 Dye)
{
    const FIntVector Garment(Index,Quality,Dye);
    if (HealthPoints <= 0 || (bEquip && !OwnedGear.Contains(Garment)) || Index < 0 || Index >= UE_ARRAY_COUNT(SurvivalGear))
        return;
    if (bEquip ? WornGear.Contains(Garment) : !IsWearing(Index)) return;
    WornGear.RemoveAll([Index](FIntVector Other) {
        return FCString::Strcmp(SurvivalGear[Other.X].Slot, SurvivalGear[Index].Slot) == 0;
    });
    if (bEquip) WornGear.Add(Garment);
    USurvivalAcoustics::WorldEvent(this,ESurvivalSound::Cloth,GetActorLocation());
    RefreshGear();
    ForceNetUpdate();
}

static FLinearColor GarmentDye(int32 Dye)
{
    constexpr float Shade=.12f;
    if (Dye==1) return FLinearColor(.35f,Shade,Shade);
    if (Dye==2) return FLinearColor(Shade,.26f,Shade);
    return FLinearColor(Shade,.18f,.34f);
}

void ASurvivalCharacter::RefreshGear()
{
    RefreshViewmodelGear(SidearmViewmodel);
    RefreshViewmodelGear(RifleViewmodel);
    for (USkeletalMeshComponent* Part : GearMeshes)
        if (Part) Part->DestroyComponent();
    GearMeshes.Reset();
    for (FIntVector Worn : WornGear)
    {
        const int32 Index=Worn.X;
        if (Index < 0 || Index >= UE_ARRAY_COUNT(SurvivalGear)) continue;
        const auto& Gear = SurvivalGear[Index];
        const TCHAR* MeshId = Gear.MeshOverride ? Gear.MeshOverride : Gear.Id;
        const FString Path = FString::Printf(TEXT("/Game/Art/Equipment/%s/Tailored/SK_%s.SK_%s"), MeshId, MeshId, MeshId);
        USkeletalMesh* Garment = LoadObject<USkeletalMesh>(nullptr, *Path);
        if (!Garment) continue;
        auto* Part = NewObject<USkeletalMeshComponent>(this);
        Part->SetupAttachment(GetMesh());
        Part->SetSkeletalMesh(Garment);
        if (Worn.Z)
        {
            for (int32 Slot=0; Slot<Part->GetNumMaterials(); ++Slot)
            {
                auto* Material=Part->CreateDynamicMaterialInstance(Slot);
                if (!Material) continue;
                FLinearColor Original;
                if (Material->GetVectorParameterValue(FMaterialParameterInfo(TEXT("BaseColorFactor")),Original))
                    Material->SetVectorParameterValue(TEXT("BaseColorFactor"),Original*GarmentDye(Worn.Z));
                else if (auto* Cloth=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Art/Crossroads/DressedSidearm/M_PlayerArmCloth.M_PlayerArmCloth")))
                    if (auto* Tint=Part->CreateDynamicMaterialInstance(Slot,Cloth))
                    {
                        Tint->SetVectorParameterValue(TEXT("GearColor"),GarmentDye(Worn.Z));
                        Tint->SetScalarParameterValue(TEXT("ThicknessCm"),0.f);
                    }
            }
        }
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetLeaderPoseComponent(GetMesh());
        Part->RegisterComponent();
        Part->SetOwnerNoSee(!bThirdPerson && !bCharacterPortrait);
        GearMeshes.Add(Part);
    }
    if (bInventoryOpen) ShowWeaponPortrait(InspectedWeapon != ESurvivalItem::None, bCharacterPortrait);
    else RefreshAttachments();
}

void ASurvivalCharacter::RefreshViewmodelGear(USkeletalMeshComponent* Viewmodel)
{
    const USkeletalMesh* ViewmodelMesh = Viewmodel->GetSkeletalMeshAsset();
    if (!IsLocallyControlled() || !ViewmodelMesh) return;

    const FSurvivalGearDefinition* OuterLayer = nullptr;
    const FSurvivalGearDefinition* BodyLayer = nullptr;
    const FSurvivalGearDefinition* Gloves = nullptr;
    for (FIntVector Worn : WornGear)
    {
        const int32 Index=Worn.X;
        if (Index < 0 || Index >= UE_ARRAY_COUNT(SurvivalGear)) continue;
        const auto& Gear = SurvivalGear[Index];
        if (FCString::Strcmp(Gear.Slot, TEXT("Torso")) == 0 && Gear.ViewmodelColor.A > 0.0f)
            OuterLayer = &Gear;
        else if (FCString::Strcmp(Gear.Slot, TEXT("Body")) == 0)
            BodyLayer = &Gear;
        else if (FCString::Strcmp(Gear.Slot, TEXT("Hands")) == 0)
            Gloves = &Gear;
    }

    UMaterialInterface* Cloth = nullptr;
    const auto& Materials = ViewmodelMesh->GetMaterials();
    for (int32 Index = 0; Index < Materials.Num(); ++Index)
    {
        const auto& Slot = Materials[Index];
        FString Name = Slot.MaterialSlotName.ToString();
        if (!Name.Contains(TEXT("Viewmodel")) && Slot.MaterialInterface)
            Name = Slot.MaterialInterface->GetName();
        const FSurvivalGearDefinition* Layer = nullptr;
        if (Name.Contains(TEXT("ViewmodelUpperSleeves"))) Layer = OuterLayer ? OuterLayer : BodyLayer;
        else if (Name.Contains(TEXT("ViewmodelSleeves")))
            Layer = OuterLayer && !OuterLayer->bShortSleeves ? OuterLayer : BodyLayer;
        else if (Name.Contains(TEXT("Gloves"))) Layer = Gloves;
        else continue;

        if (!Layer || Layer->ViewmodelColor.A <= 0.0f)
        {
            Viewmodel->SetMaterial(Index, nullptr);
            continue;
        }
        if (!Cloth)
            Cloth = LoadObject<UMaterialInterface>(nullptr,
                TEXT("/Game/Art/Crossroads/DressedSidearm/M_PlayerArmCloth.M_PlayerArmCloth"), nullptr, LOAD_NoWarn);
        if (!Cloth) return;
        auto* Material = Cast<UMaterialInstanceDynamic>(Viewmodel->GetMaterial(Index));
        if (!Material)
            Material = Viewmodel->CreateDynamicMaterialInstance(Index, Cloth);
        if (Material)
        {
            const auto* Worn=WornGear.FindByPredicate([Layer](FIntVector G){return &SurvivalGear[G.X]==Layer;});
            Material->SetVectorParameterValue(TEXT("GearColor"),Worn && Worn->Z ? GarmentDye(Worn->Z) : Layer->ViewmodelColor);
            Material->SetScalarParameterValue(TEXT("Camo"), Layer->ViewmodelCamo);
            Material->SetScalarParameterValue(TEXT("ThicknessCm"), Layer == Gloves ? .15f : .55f);
        }
    }
}

void ASurvivalCharacter::ShowWeaponPortrait(bool bWeapon, bool bCharacter)
{
    bCharacterPortrait = bInventoryOpen && bCharacter;
    if (!bCharacterPortrait)
        for (UTextRenderComponent* Pin : WoundPins) if (Pin) Pin->SetVisibility(false);
    const bool bCapture = bInventoryOpen && (bWeapon || bCharacterPortrait);
    PortraitCapture->bCaptureEveryFrame = bCapture;
    GetMesh()->SetOwnerNoSee(!bThirdPerson && !bCharacterPortrait);
    for (USkeletalMeshComponent* Part : GearMeshes) Part->SetOwnerNoSee(!bThirdPerson && !bCharacterPortrait);
    InspectionWeapon->SetVisibility(bInventoryOpen && bWeapon);
    if (!bCapture) { RefreshAttachments(); return; }
    if (!PortraitTexture)
    {
        PortraitTexture = NewObject<UTextureRenderTarget2D>(this);
        PortraitTexture->ClearColor = FLinearColor(0.035f,0.045f,0.05f);
        PortraitTexture->InitCustomFormat(384, 512, PF_B8G8R8A8, false);
        PortraitCapture->TextureTarget = PortraitTexture;
    }
    PortraitCapture->ClearShowOnlyComponents();
    for (UTextRenderComponent* Pin : WoundPins) if (bCharacterPortrait && Pin) PortraitCapture->ShowOnlyComponent(Pin);
    FVector Focus = GetMesh()->Bounds.Origin;
    double Distance = 225;
    const int32 Id = GetWeaponId(InspectedWeapon);
    UStaticMesh* PreviewSurface = bWeapon && WeaponItems.IsValidIndex(Id) ? FirearmWorldMesh(WeaponItems[Id].Firearm) : nullptr;
    InspectionWeapon->EmptyOverrideMaterials();
    InspectionWeapon->SetStaticMesh(PreviewSurface);
    if (PreviewSurface)
    {
        InspectionWeapon->SetRelativeTransform(PlaceWeaponSurface(InspectionWeapon, FirearmLength[WeaponItems[Id].Firearm],
            FRotator(0,90,0), FVector::ZeroVector));
        PortraitCapture->ShowOnlyComponent(InspectionWeapon);
        Focus = InspectionWeapon->Bounds.Origin;
        Distance = FMath::Max(25., InspectionWeapon->Bounds.SphereRadius * 3.5);
    }
    else if (bCharacterPortrait)
    {
        PortraitCapture->ShowOnlyComponent(GetMesh());
        for (USkeletalMeshComponent* Part : GearMeshes) PortraitCapture->ShowOnlyComponent(Part);
    }
    FVector Direction = (GetActorForwardVector() + .24 * GetActorRightVector()).GetSafeNormal();
    if (bCharacterPortrait) Direction = Direction.RotateAngleAxis(CharacterPortraitYaw, FVector::UpVector);
    PortraitCapture->FOVAngle = 45;
    PortraitCapture->SetWorldLocationAndRotation(Focus + Direction * Distance, (-Direction).Rotation());
    RefreshAttachments();
    PortraitCapture->CaptureSceneDeferred();
}

void ASurvivalCharacter::RotateCharacterPortrait(float Degrees)
{
    if (!bCharacterPortrait) return;
    CharacterPortraitYaw = FMath::UnwindDegrees(CharacterPortraitYaw + Degrees);
    const FVector Direction = (GetActorForwardVector() + .24 * GetActorRightVector()).GetSafeNormal()
        .RotateAngleAxis(CharacterPortraitYaw, FVector::UpVector);
    const FVector Focus = GetMesh()->Bounds.Origin;
    PortraitCapture->SetWorldLocationAndRotation(Focus + Direction * 225.0, (-Direction).Rotation());
}

bool ASurvivalCharacter::CanQuickSlot(ESurvivalItem Item)
{
    return IsPharmaceuticalOrRecreational(Item) || IsWeaponItem(Item) || IsModernTool(Item) || ASurvivalStation::IsKit(Item) || Item == ESurvivalItem::SiphonKit || Item == ESurvivalItem::Hammer
        || Item == ESurvivalItem::StoneAxe || Item == ESurvivalItem::StoneSpear || Item == ESurvivalItem::StrainedWater
        || Item == ESurvivalItem::RoastGame || Item == ESurvivalItem::GameStew
        || Item == ESurvivalItem::RawWater || Item == ESurvivalItem::GrilledMeal || Item == ESurvivalItem::OvenMeal || Item == ESurvivalItem::Food
        || Item == ESurvivalItem::Water || Item == ESurvivalItem::EmptyBottle
        || Item == ESurvivalItem::Bandage || Item == ESurvivalItem::FieldDressing;
}

bool ASurvivalCharacter::SplitSelection()
{
    const int32 From = SelectedPackSlot;
    if (!bInventoryOpen || !Pack.IsValidIndex(From) || Pack[From].Count < 2) return false;
    const int32 To = FindFreePackCell();
    return To != INDEX_NONE && MovePackStack(From, To, true);
}

void ASurvivalCharacter::ServerCycleDye_Implementation(int32 Index,int32 Quality,int32 Dye)
{
    const FIntVector Garment(Index,Quality,Dye);
    if (HealthPoints<=0 || !HasSpareGarment(Garment)) return;
    OwnedGear.RemoveSingle(Garment);
    OwnedGear.Emplace(Index,Quality,(Dye+1)%4);
    SyncPack();
    ForceNetUpdate();
}

void ASurvivalCharacter::ServerDropGear_Implementation(int32 Index, int32 Quality, int32 Dye)
{
    const FIntVector Garment(Index,Quality,Dye);
    if (HealthPoints<=0 || !HasSpareGarment(Garment)) return;
    FSurvivalLoot Loot;
    Loot.GearIndex = Index;
    Loot.GearQuality=Quality;
    Loot.Dye=Dye;
    if (!ASurvivalSupplyCrate::Drop(*this, Loot)) return;
    OwnedGear.RemoveSingle(Garment);
}

bool ASurvivalCharacter::CanDropSelection() const
{
    FSurvivalLoot Loot;
    if (HasAuthority() && bInventoryOpen && IsAttachmentItem(GetPackItem(SelectedPackSlot))) return true;
    return HasAuthority() && bInventoryOpen && Pack.IsValidIndex(SelectedPackSlot)
        && !Pack[SelectedPackSlot].IsEmpty() && !SurvivalItemHasQuality(Pack[SelectedPackSlot].Item)
        && Loot.StackCount(Pack[SelectedPackSlot].Item);
}

void ASurvivalCharacter::DropSelection()
{
    if (!CanDropSelection()) return;
    const FSurvivalPackCell Cell = Pack[SelectedPackSlot];
    FSurvivalLoot Loot;
    Loot.Generator = Cell.Generator;
    const int32 Amount = FMath::Min(Cell.Count, GetItemCount(Cell.Item));
    if (IsAttachmentItem(Cell.Item)) Loot.LooseAttachment = static_cast<uint8>(Cell.Item);
    else *Loot.StackCount(Cell.Item) = Amount;
    if (Amount > 0 && ASurvivalSupplyCrate::Drop(*this, Loot))
    {
        Acoustics->Action(ESurvivalSound::Gear);
        if (!IsAttachmentItem(Cell.Item)) ChangeItemCount(Cell.Item, -Amount);
        Pack[SelectedPackSlot] = {};
        SyncPack();
        SetSelectedInventoryItem(ESurvivalItem::None);
    }
}

int32 ASurvivalCharacter::GetWeaponId(ESurvivalItem Weapon) const
{
    if (bInventoryOpen && InspectedWeapon == Weapon && WeaponItems.IsValidIndex(InspectedWeaponId))
        return InspectedWeaponId;
    if (bInventoryOpen && WeaponItems.IsValidIndex(SelectedWeaponId) && WeaponItems[SelectedWeaponId].Item == Weapon)
        return SelectedWeaponId;
    const auto& Active = Toolbelt[ActiveHotbarSlot];
    if (Active.Item == Weapon && WeaponItems.IsValidIndex(Active.WeaponId))
        return Active.WeaponId;
    return WeaponItems.IndexOfByPredicate([Weapon](const auto& Instance){ return Instance.Item == Weapon; });
}

void ASurvivalCharacter::InspectWeapon(ESurvivalItem Weapon)
{
    InspectedWeaponId = INDEX_NONE;
    if (Weapon != ESurvivalItem::None) InspectedWeaponId = GetWeaponId(Weapon);
    InspectedWeapon = Weapon;
}

void ASurvivalCharacter::SelectToolbeltItem(int32 Slot)
{
    SetSelectedInventoryItem(Toolbelt[Slot].Item);
    SelectedWeaponId = Toolbelt[Slot].WeaponId;
}

void ASurvivalCharacter::CancelWeaponReloadOnSwitch(int32 PreviousWeaponId)
{
    if (PreviousWeaponId == Toolbelt[ActiveHotbarSlot].WeaponId) return;
    CancelReloadGesture();
    FieldDrawAt = FieldActionAt = RifleShotEndsAt = -1.;
    ReleaseTrigger();
    ReloadCompleteAt = -1.0;
    RifleReloadAt = -1.0;
}

const FSurvivalWeaponAssembly& ASurvivalCharacter::GetWeaponAssembly(ESurvivalItem Weapon) const
{
    static const FSurvivalWeaponAssembly DefaultAssembly;
    const int32 Id = GetWeaponId(Weapon);
    return WeaponItems.IsValidIndex(Id) ? WeaponItems[Id].Assembly : DefaultAssembly;
}

int32 ASurvivalCharacter::GetWeaponQuality(int32 WeaponId) const
{
    return WeaponItems.IsValidIndex(WeaponId) ? WeaponItems[WeaponId].Assembly.GetQuality() : 0;
}

int32 ASurvivalCharacter::GetAmmo() const
{
    const int32 Id = Toolbelt[ActiveHotbarSlot].WeaponId;
    return IsSidearmSelected() && WeaponItems.IsValidIndex(Id) ? WeaponItems[Id].Ammo : 0;
}

int32 ASurvivalCharacter::GetRifleAmmo() const
{
    const int32 Id = Toolbelt[ActiveHotbarSlot].WeaponId;
    return IsRifleSelected() && WeaponItems.IsValidIndex(Id) ? WeaponItems[Id].Ammo : 0;
}

bool ASurvivalCharacter::CanInspectWeapon(ESurvivalItem Item) const
{
    if (!bInventoryOpen || HealthPoints <= 0) return false;
    if (IsFieldWeapon(Item)) return Item != ESurvivalItem::PrimitiveBow && GetWeaponId(Item) != INDEX_NONE;
    if (Item == ESurvivalItem::Sidearm || FSurvivalWeaponAssembly::PartIndex(Item, ESurvivalItem::Sidearm) != INDEX_NONE)
        return bHasSidearm && !IsReloading();
    return (Item == ESurvivalItem::Rifle || FSurvivalWeaponAssembly::PartIndex(Item) != INDEX_NONE) && CanModifyRifle();
}

bool ASurvivalCharacter::HasWeaponMod(ESurvivalItem Weapon, int32 Mod) const
{
    const int32 Id = GetWeaponId(Weapon);
    return WeaponItems.IsValidIndex(Id) && Mod >= 0 && Mod < UE_ARRAY_COUNT(WeaponMods)
        && (WeaponItems[Id].Mods & (1ull << Mod));
}

bool ASurvivalCharacter::SupportsAttachment(int32 Mod) const
{
    return WeaponItems.IsValidIndex(InspectedWeaponId) &&
        FirearmAccepts(FirearmIndex(InspectedWeapon, WeaponItems[InspectedWeaponId].Firearm), Mod);
}

int32 ASurvivalCharacter::InstalledOnMount(int32 Mount) const
{
    for (int32 Mod = 0; Mod < WeaponModCount; ++Mod)
        if (static_cast<int32>(WeaponMods[Mod].Slot) == Mount && HasWeaponMod(InspectedWeapon, Mod)) return Mod;
    return INDEX_NONE;
}

bool ASurvivalCharacter::FitAttachment(int32 PackSlot, int32 Mount)
{
    if (!Pack.IsValidIndex(PackSlot) || !CanInspectWeapon(InspectedWeapon)) return false;
    auto& Cell = Pack[PackSlot];
    if (!IsAttachmentItem(Cell.Item) || Cell.Count != 1) return false;
    const int32 Mod = AttachmentIndex(Cell.Item);
    const int32 Target = static_cast<int32>(WeaponMods[Mod].Slot);
    if (!SupportsAttachment(Mod) || (Mount != INDEX_NONE && Mount != Target) ||
        GetWeaponQuality(InspectedWeaponId) < RequiredMountQuality(InspectedWeapon, Target)) return false;
    auto& Installed = WeaponItems[InspectedWeaponId].Mods;
    const int32 Previous = InstalledOnMount(Target);
    if (Previous == Mod) return false;
    Cell = {};
    if (Previous != INDEX_NONE)
    {
        Installed &= ~(1ull << Previous);
        Cell = {AttachmentItem(Previous), 1};
    }
    Installed |= 1ull << Mod;
    RefreshAttachments();
    return true;
}

bool ASurvivalCharacter::RemoveAttachment(int32 Mount)
{
    if (!WeaponItems.IsValidIndex(InspectedWeaponId) || !CanInspectWeapon(InspectedWeapon)) return false;
    const int32 Mod = InstalledOnMount(Mount);
    if (Mod == INDEX_NONE) return false;
    const int32 Slot = FindFreePackCell();
    if (Slot == INDEX_NONE) return false;
    Pack[Slot] = {AttachmentItem(Mod), 1};
    WeaponItems[InspectedWeaponId].Mods &= ~(1ull << Mod);
    RefreshAttachments();
    return true;
}

float ASurvivalCharacter::WeaponRecoil(ESurvivalItem Weapon) const
{
    float Scale = 1;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(WeaponMods); ++Index)
        if (HasWeaponMod(Weapon,Index)) Scale *= WeaponMods[Index].RecoilMultiplier;
    return Scale/TemporaryWeaponProficiency();
}

void ASurvivalCharacter::RefreshAttachments()
{
    for (USceneComponent* Emitter : AttachmentEmitters)
        if (Emitter) Emitter->DestroyComponent();
    AttachmentEmitters.Reset();
    WhiteLamp.Reset();
    InfraredFlood.Reset();
    InfraredSpot.Reset();
    NextLampUpdate = 0.;
    for (UStaticMeshComponent* Part : AttachmentMeshes)
        if (Part) Part->DestroyComponent();
    AttachmentMeshes.Reset();
    LensParent.Reset();
    HeldOptic = INDEX_NONE;
    LensRadiusCm = 0.;
    const bool bPreview = bInventoryOpen && InspectedWeapon != ESurvivalItem::None && InspectionWeapon->IsVisible();
    const ESurvivalItem Weapon = bPreview ? InspectedWeapon : GetHotbarItem(ActiveHotbarSlot);
    const bool bRifle = Weapon != ESurvivalItem::Sidearm;
    if (!IsWeaponItem(Weapon) || (bInventoryOpen && !bPreview) || bBuildMode || HealthPoints <= 0) return;
    UStaticMeshComponent* WorldMesh = bRifle ? RifleWorldMesh.Get() : Sidearm ? Sidearm->GetWeaponMesh() : nullptr;
    UStaticMeshComponent* Model = bPreview ? InspectionWeapon.Get() : WorldMesh;
    const int32 InstanceId = GetWeaponId(Weapon);
    if (!WeaponItems.IsValidIndex(InstanceId)) return;
    const auto& Assembly = WeaponItems[InstanceId].Assembly;
    const int32 GunModel=FirearmIndex(Weapon,WeaponItems[InstanceId].Firearm);
    const bool bFitting=!bPreview && GunModel==FitModel && FitMod!=INDEX_NONE;
    const auto ShowMod=[&](int32 Index)
    {
        if (bFitting && WeaponMods[Index].Slot==WeaponMods[FitMod].Slot) return Index==FitMod;
        return HasWeaponMod(Weapon,Index);
    };
    int32 Optic = INDEX_NONE;
    for (int32 I = 0; I < WeaponModCount; ++I)
        if (WeaponMods[I].Slot == EWeaponMount::Optic && ShowMod(I)) { Optic = I; break; }
    const bool bOptic = Optic != INDEX_NONE;
    const bool bFactoryScope=ShowMod(FactoryScope);
    const bool bMoveScope=bFactoryScope && !AttachmentOffset(GunModel,FactoryScope).Equals(FTransform::Identity);
    // Material sections retain the authored skin weights and move with the animation.
    const auto ApplySections = [&](UMeshComponent* Component)
    {
        if (!Component) return;
        UMaterialInterface* Hidden = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Art/Crossroads/Arsenal/M_RemovedPart.M_RemovedPart"), nullptr, LOAD_NoWarn);
        if (!Hidden) return;
        auto* SkinnedComponent = Cast<USkeletalMeshComponent>(Component);
        if (SkinnedComponent) SkinnedComponent->SetForceDisableNanite(true);
        if (auto* Static = Cast<UStaticMeshComponent>(Component)) Static->SetForceDisableNanite(true);
        const auto Names = Component->GetMaterialSlotNames();
        for (int32 Index = 0; Index < Names.Num(); ++Index)
        {
            FString Name = Names[Index].ToString();
            const UMaterialInterface* Original = nullptr;
            if (const auto* Static = Cast<UStaticMeshComponent>(Component); Static && Static->GetStaticMesh())
                Original = Static->GetStaticMesh()->GetMaterial(Index);
            if (SkinnedComponent && SkinnedComponent->GetSkeletalMeshAsset())
            {
                const auto& Materials = SkinnedComponent->GetSkeletalMeshAsset()->GetMaterials();
                if (Materials.IsValidIndex(Index)) Original = Materials[Index].MaterialInterface;
            }
            if (Original) Name += TEXT(" ") + Original->GetName();
            if (SkinnedComponent && Name.Contains(TEXT("Viewmodel")) &&
                (Name.Contains(TEXT("Sleeve")) || Name.Contains(TEXT("Gloves"))))
            {
                if (ThirdPersonWeaponRig()) Component->SetMaterial(Index, Hidden);
                else if (Component->GetMaterial(Index)==Hidden) Component->SetMaterial(Index,nullptr);
                continue;
            }
            const int32 Prefix = Name.Find(TEXT("GunPart"));
            if (Prefix == INDEX_NONE || Name.Len() <= Prefix + 7) continue;
            const int32 Slot = Name[Prefix + 7] - '0';
            if (GunModel == 4 && Slot == 5)
            {
                Component->SetMaterial(Index, !bOptic && Assembly.GetPartQuality(1)>0 ? nullptr : Hidden);
                continue;
            }
            if (Slot < 0 || Slot > 4) continue;
            const bool bInstalled = Slot == 4 ? (bFactoryScope && !bMoveScope) : Assembly.GetPartQuality(Slot) > 0;
            const bool bIron = Name.Contains(TEXT("IronSight"));
            const bool bShow = bInstalled && !(bOptic && bIron);
            Component->SetMaterial(Index, bShow ? nullptr : Hidden);
            if (bIron && SkinnedComponent && SkinnedComponent->GetSkeletalMeshAsset())
            {
                const auto* Render = SkinnedComponent->GetSkeletalMeshAsset()->GetResourceForRendering();
                for (int32 Lod = 0; Render && Lod < Render->LODRenderData.Num(); ++Lod)
                {
                    const auto& Sections = Render->LODRenderData[Lod].RenderSections;
                    for (int32 Section = 0; Section < Sections.Num(); ++Section)
                        if (Sections[Section].MaterialIndex == Index)
                            SkinnedComponent->ShowMaterialSection(Index, Section, bShow, Lod);
                }
            }
        }
    };
    ApplySections(Model);
    if (!bPreview)
    {
        auto* View = bRifle ? RifleViewmodel.Get() : SidearmViewmodel.Get();
        ApplySections(View);
        if (!bThirdPerson) RefreshViewmodelGear(View);
    }
    const bool bViewmodel = !bPreview && (!bThirdPerson || ThirdPersonWeaponRig());
    if (bViewmodel) HeldOptic = Optic;
    UMeshComponent* Parent = Model;
    if (bViewmodel)
    {
        if (!bThirdPerson && HeldWeaponSurface->GetStaticMesh()) Parent = HeldWeaponSurface.Get();
        else
        {
            Parent = bRifle ? RifleViewmodel.Get() : SidearmViewmodel.Get();
        }
    }
    if (!Parent || !Parent->DoesSocketExist(TEXT("MountMuzzle")) || !Parent->DoesSocketExist(TEXT("MountRear"))) return;
    if (bViewmodel && Parent == HeldWeaponSurface.Get()) ApplySections(Parent);
    const double Cm = FVector::Dist(Parent->GetSocketLocation(TEXT("MountRear")),
        Parent->GetSocketLocation(TEXT("MountMuzzle"))) / FirearmLength[FirearmIndex(Weapon, WeaponItems[InstanceId].Firearm)];
    if (Cm <= UE_SMALL_NUMBER) return;
    // The sniper donor only ships its scope. Give the bare rifle a notch and post on one sight line.
    if (GunModel == 1 && !bOptic && Assembly.GetPartQuality(1)>0 && Parent->DoesSocketExist(TEXT("MountOptic")))
    {
        const FTransform Rail = Parent->GetSocketTransform(TEXT("MountOptic"));
        const FTransform Frame(Rail.GetRotation(),Rail.GetLocation());
        const FVector Muzzle = Frame.InverseTransformPosition(Parent->GetSocketLocation(TEXT("MountMuzzle"))) / Cm;
        UStaticMesh* Block = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        UMaterialInterface* Steel = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Art/Crossroads/Building/M_DefenseSteel.M_DefenseSteel"));
        auto AddBlade = [&](FVector Center,FVector Size)
        {
            auto* Blade = NewObject<UStaticMeshComponent>(this);
            Blade->SetupAttachment(Parent,TEXT("MountOptic"));
            Blade->SetStaticMesh(Block);
            if (Steel) Blade->SetMaterial(0,Steel);
            const FTransform WorldPose(Frame.GetRotation(),Frame.TransformPosition(Center*Cm),Size*Cm/100.);
            Blade->SetRelativeTransform(WorldPose.GetRelativeTransform(Rail));
            Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Blade->SetCanEverAffectNavigation(false);
            Blade->SetOnlyOwnerSee(bViewmodel);
            Blade->SetVisibleInSceneCaptureOnly(bPreview);
            Blade->RegisterComponent();
            AttachmentMeshes.Add(Blade);
            if (bPreview) PortraitCapture->ShowOnlyComponent(Blade);
        };
        AddBlade(FVector(0,0,.2),FVector(.8,1.5,.4));
        for (double Side : {-.5,.5}) AddBlade(FVector(0,Side,.8),FVector(.65,.5,.8));
        if (Assembly.GetPartQuality(2)>0 && Muzzle.Z<1.2)
            AddBlade(FVector(Muzzle.X-2.,0,(1.2+Muzzle.Z)*.5),FVector(.55,.18,1.2-Muzzle.Z));
    }
    constexpr const TCHAR* MountNames[] = {TEXT("MountOptic"), TEXT("MountMuzzle"), TEXT("MountLaser"),
        TEXT("MountMagazine"), TEXT("MountLight"), TEXT("MountUnderbarrel"), TEXT("MountSling"), TEXT("MountAction"), TEXT("MountStock")};
    if (bViewmodel && bFactoryScope && Parent->DoesSocketExist(TEXT("ViewScopeEye")))
    {
        LensParent = Parent;
        LocalLensCenter = Parent->GetSocketTransform(TEXT("ViewScopeEye"),RTS_Component).GetLocation();
        LensRadiusCm = 1.75 * Cm;
    }
    else if (bViewmodel && bFactoryScope && Parent->DoesSocketExist(TEXT("MountOptic")))
    {
        LensParent = Parent;
        const FTransform Rail = Parent->GetSocketTransform(TEXT("MountOptic"));
        const FVector Eye = Rail.GetLocation() + Rail.GetRotation().RotateVector(FVector(-8.,0,2.)*Cm);
        LocalLensCenter = Parent->GetComponentTransform().InverseTransformPosition(Eye);
        LensRadiusCm = 1.75 * Cm;
    }
    auto Mount = [&](int32 Index, const TCHAR* Asset)
    {
        const auto& Mod=WeaponMods[Index];
        const FTransform Offset=AttachmentOffset(GunModel,Index);
        const FName Bone(MountNames[static_cast<int32>(Mod.Slot)]);
        const FTransform Anchor = Parent->GetSocketTransform(Bone);
        auto* Part = NewObject<UStaticMeshComponent>(this);
        Part->SetupAttachment(Parent, Bone);
        Part->SetForceDisableNanite(true);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        UStaticMesh* ArtMesh = Asset ? LoadObject<UStaticMesh>(nullptr, *FString::Printf(
            TEXT("/Game/Art/Crossroads/Arsenal/%s/%s.%s"), Asset, Asset, Asset), nullptr, LOAD_NoWarn) : nullptr;
        Part->SetStaticMesh(ArtMesh ? ArtMesh : LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        if (!ArtMesh)
        {
            if (UMaterialInterface* Finish = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Art/Crossroads/Building/M_DefenseSteel.M_DefenseSteel")))
                Part->SetMaterial(0,Finish);
        }
        const auto ArtBounds = Part->GetStaticMesh()->GetBounds();
        const FVector Extent = ArtBounds.BoxExtent;
        const bool bWindow = ArtMesh && Part->DoesSocketExist(TEXT("OpticEye")) && Part->DoesSocketExist(TEXT("OpticRim"));
        const bool AuthoredFrame = Index == Foregrip || Index == ExtendedMagazine || Index == QuickMagazine ||
            Index == GripWrap || Index == BarrelWeight || Index == Sling || Index == FasterBolt;
        const FQuat Orient = AuthoredFrame ? FQuat::Identity : bWindow ? Part->GetSocketTransform(TEXT("OpticEye"), RTS_Component).GetRotation().Inverse() : !ArtMesh ? FQuat::Identity : Extent.Z >= Extent.X && Extent.Z >= Extent.Y ?
            FRotator(90,0,0).Quaternion() : Extent.Y > Extent.X ? FRotator(0,90,0).Quaternion() : FQuat::Identity;
        const FVector Scale = ArtMesh ? FVector(Cm * Mod.Dimensions.GetMax() / FMath::Max(.001, 2 * Extent.GetMax())) :
            Mod.Dimensions * Cm / 100.;
        const FBox Box = ArtBounds.GetBox().TransformBy(FTransform(Orient, FVector::ZeroVector, Scale));
        FVector Contact = Box.GetCenter();
        switch (Mod.Slot)
        {
        case EWeaponMount::Muzzle: Contact.X = Box.Min.X; break;
        case EWeaponMount::Optic: Contact.Z = Box.Min.Z; break;
        case EWeaponMount::Magazine: case EWeaponMount::Underbarrel: Contact.Z = Box.Max.Z; break;
        case EWeaponMount::Light: case EWeaponMount::Sling: Contact.Y = Box.Max.Y; break;
        case EWeaponMount::Laser: case EWeaponMount::Action: Contact.Y = Box.Min.Y; break;
        default: break;
        }
        if (Index == ExtendedTube) Contact = FVector(Box.Min.X, Box.GetCenter().Y, Box.GetCenter().Z);
        const FQuat Frame = Anchor.GetRotation();
        const FQuat Fitted=Frame*Offset.GetRotation();
        FTransform Target(Fitted*Orient, Anchor.GetLocation()+Frame.RotateVector(Offset.GetTranslation()*Cm)
            - Fitted.RotateVector(Contact),Scale);
        if (Index==FactoryScope && Model && Model->GetStaticMesh())
        {
            // Retain the authored scope geometry and pivot relative to the optic socket.
            Part->SetStaticMesh(Model->GetStaticMesh());
            const FTransform Socket=Model->GetSocketTransform(Bone,RTS_Component);
            const double SourceLength=FVector::Dist(Model->GetSocketTransform(TEXT("MountRear"),RTS_Component).GetLocation(),
                Model->GetSocketTransform(TEXT("MountMuzzle"),RTS_Component).GetLocation());
            const double Fit=Cm*FirearmLength[GunModel]/FMath::Max(.001,SourceLength);
            const FQuat Rot=Fitted*Socket.GetRotation().Inverse();
            Target=FTransform(Rot,Anchor.GetLocation()+Frame.RotateVector(Offset.GetTranslation()*Cm)
                - Rot.RotateVector(Socket.GetLocation()*Fit),FVector(Fit));
            auto* Hidden=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Art/Crossroads/Arsenal/M_RemovedPart.M_RemovedPart"));
            const auto Slots=Part->GetMaterialSlotNames();
            for (int32 I=0; I<Slots.Num(); ++I)
            {
                const auto* Original=Part->GetStaticMesh()->GetMaterial(I);
                const bool Scope=Slots[I].ToString().Contains(TEXT("GunPart4")) || (Original && Original->GetName().Contains(TEXT("GunPart4")));
                Part->SetMaterial(I,Scope ? nullptr : Hidden);
            }
        }
        FTransform Relative = Target.GetRelativeTransform(Anchor);
        // Receiver sockets define the ready fit. Magazines and the pump grip must
        // then follow the driven part throughout the animation.
        auto* Skin = Cast<USkeletalMeshComponent>(Parent);
        if (Skin && Skin->GetSkeletalMeshAsset() &&
            (Index == ExtendedMagazine || Index == QuickMagazine || (Index == Foregrip && GunModel == PumpShotgunModel)))
        {
            constexpr const TCHAR* Moving[] = {TEXT("Pmag_061"),TEXT("Sniper_mag"),TEXT("Mag_019"),nullptr,
                TEXT("Mag_060"),TEXT("R0_n77"),TEXT("R43_n64"),TEXT("R0_n183"),TEXT("R0_n1081"),
                nullptr,nullptr,nullptr,nullptr,nullptr,TEXT("Magazine_0732"),TEXT("Pump_061")};
            static_assert(UE_ARRAY_COUNT(Moving)==UE_ARRAY_COUNT(Arsenal));
            const auto* Mesh = Skin->GetSkeletalMeshAsset();
            const auto* Socket = Mesh->FindSocket(Bone);
            const FName Driven(Moving[GunModel] ? Moving[GunModel] : TEXT(""));
            const int32 DrivenIndex = Skin->GetBoneIndex(Driven);
            if (Socket && DrivenIndex != INDEX_NONE)
            {
                const FTransform RestMount = Socket->GetSocketLocalTransform() *
                    FTransform(Mesh->GetComposedRefPoseMatrix(Skin->GetBoneIndex(Socket->BoneName)));
                Relative = (Relative*RestMount).GetRelativeTransform(FTransform(Mesh->GetComposedRefPoseMatrix(DrivenIndex)));
                Part->SetupAttachment(Parent, Driven);
            }
        }
        Part->SetRelativeTransform(Relative);
        Part->SetVisibleInSceneCaptureOnly(bPreview);
        Part->SetOnlyOwnerSee(bViewmodel);
        Part->RegisterComponent();
        AttachmentMeshes.Add(Part);
        if (bViewmodel && Mod.Slot == EWeaponMount::Optic && (bWindow || (Index == FactoryScope && LensParent.IsValid())))
        {
            if (Index == FactoryScope && LensParent.IsValid())
            {
                const FVector Eye = Parent->GetComponentTransform().TransformPosition(LocalLensCenter);
                const FVector Adjusted = Target.GetLocation() + Target.GetRotation().RotateVector(
                    Model->GetSocketTransform(Bone,RTS_Component).GetLocation()*Target.GetScale3D().X)
                    + Fitted.RotateVector(Frame.UnrotateVector(Eye-Anchor.GetLocation()));
                LocalLensCenter = Target.InverseTransformPosition(Adjusted);
            }
            else if (bWindow)
            {
                LocalLensCenter = Part->GetSocketTransform(TEXT("OpticEye"), RTS_Component).GetLocation();
                LensRadiusCm = FVector::Dist(Part->GetSocketLocation(TEXT("OpticEye")), Part->GetSocketLocation(TEXT("OpticRim")));
            }
            LensParent = Part;
        }
        if (bPreview) PortraitCapture->ShowOnlyComponent(Part);
    };
    for (int32 Index=0; Index<UE_ARRAY_COUNT(WeaponMods); ++Index)
        if (ShowMod(Index))
        {
            if ((Index == FactoryScope && !bMoveScope) || Index == BurstTrigger || Index == AutoTrigger || Index == PumpActionKit || Index == BowBinding || Index == KnifeWrap || Index == KnifeBalance) continue;
            const auto& Mod = WeaponMods[Index];
            if (static_cast<int32>(Mod.Slot) >= UE_ARRAY_COUNT(MountNames) ||
                !Parent->DoesSocketExist(FName(MountNames[static_cast<int32>(Mod.Slot)]))) continue;
            const TCHAR* Art = nullptr;
            if (Index == ExtendedMagazine) Art = TEXT("MagazineExtension");
            else if (Index == QuickMagazine) Art = TEXT("MagazineTab");
            else if (Index == GripWrap) Art = TEXT("GripBinding");
            else if (Index == BarrelWeight) Art = TEXT("BarrelCollar");
            else if (Index == Sling) Art = TEXT("SlingLoop");
            else if (Index == FasterBolt) Art = TEXT("BoltKnob");
            else if (Index == Suppressor) Art = bRifle ? TEXT("SuppressorRifle") : TEXT("SuppressorPistol");
            else if (Index == MuzzleBrake) Art = TEXT("MuzzleBrake");
            else if (Index == VariableScope) Art = TEXT("VariableEyepiece");
            else if (Index == RailReflex) Art = TEXT("RailReflex");
            else if (Index == HoloSight) Art = TEXT("HoloWindow");
            else if (Index == IRSight) Art = TEXT("InfraredWindow");
            else if (Index == Flashlight) Art = TEXT("Flashlight");
            else if (Index == Bipod) Art = TEXT("Bipod");
            else if (Index == Foregrip) Art = TEXT("Foregrip");
            else if (Index == ExtendedTube) Art = TEXT("ExtendedTube");
            else if (Mod.Slot == EWeaponMount::Stock) Art = TEXT("Stock");
            else if (Index == ReflexSight || Index == BowSight) Art = TEXT("ReflexWindow");
            else if (Index == ThermalSight) Art = TEXT("ThermalSight");
            else if (Mod.Slot == EWeaponMount::Laser || Index == IRIlluminator) Art = TEXT("PEQ15");
            const int32 PreviousParts = AttachmentMeshes.Num();
            Mount(Index, Art);
            if (AttachmentMeshes.Num() == PreviousParts) continue;
            const bool bLaser = Mod.Slot == EWeaponMount::Laser;
            if (bPreview || !IsLocallyControlled() || (!bLaser && Mod.Slot != EWeaponMount::Light)) continue;
            const bool bInfrared = Index == IRLaser || Index == IRIlluminator;
            USpotLightComponent* Light = bInfrared ? nullptr : NewObject<USpotLightComponent>(this);
            USceneComponent* Emitter = Light ? static_cast<USceneComponent*>(Light) : NewObject<USceneComponent>(this);
            const FName Socket(MountNames[static_cast<int32>(Mod.Slot)]);
            const FTransform Rail = Parent->GetSocketTransform(Socket);
            const FTransform Frame(Rail.GetRotation(), Rail.GetLocation());
            // Start at the fitted housing's forward face. Donor mesh rotations fit the art to the rail.
            const auto* Housing = AttachmentMeshes.Last().Get();
            const FBox Bounds = Housing->GetStaticMesh()->GetBoundingBox().TransformBy(
                Housing->GetComponentTransform().GetRelativeTransform(Frame));
            FVector Exit = Bounds.GetCenter();
            Exit.X = Bounds.Max.X + .5*Cm;
            Emitter->SetupAttachment(Parent, Socket);
            Emitter->SetRelativeLocation(Rail.InverseTransformPosition(Frame.TransformPosition(Exit)));
            if (Light)
            {
                Light->SetCastShadows(!bLaser);
                Light->SetAttenuationRadius(bLaser ? 3500.f : 3200.f);
                Light->SetInnerConeAngle(bLaser ? .2f : 10.f);
                Light->SetOuterConeAngle(bLaser ? .4f : 24.f);
                if (bLaser)
                {
                    Light->SetIntensity(12000.f);
                    Light->SetLightColor(Index == RedLaser ? FLinearColor::Red : FLinearColor::Green);
                }
                else
                {
                    Light->SetIntensityUnits(ELightUnits::Candelas);
                    Light->SetInverseExposureBlend(0.f);
                    Light->SetIntensity(1200.f);
                    Light->SetVisibility(WeaponItems[InstanceId].bLightOn);
                    WhiteLamp = Light;
                }
            }
            else if (bLaser) InfraredSpot = Emitter;
            else InfraredFlood = Emitter;
            Emitter->RegisterComponent();
            AttachmentEmitters.Add(Emitter);
        }
}

bool ASurvivalCharacter::TraceBuildContact(const FVector& Point, double Reach, bool bPlan, FHitResult& Hit) const
{
    if (Point.ContainsNaN() || !HasReachTo(Point, Reach + 2.)) return false;
    const FVector Eye = FirstPersonCamera->GetComponentLocation();
    return GetWorld()->LineTraceSingleByChannel(Hit, Eye, Point + (Point-Eye).GetSafeNormal()*4.,
        bPlan ? ECC_GameTraceChannel1 : ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(SharedPlan), false, this))
        && FVector::DistSquared(Point, Hit.ImpactPoint) < 36.;
}

void ASurvivalCharacter::ServerQueuePlan_Implementation(int32 Piece, int32 Turns, bool bPlan, FVector_NetQuantize10 Contact)
{
    FHitResult Hit;
    if (HealthPoints <= 0 || !GetPlayerBuildPieces().Contains(Piece) || Turns < 0 || Turns > 3 ||
        !TraceBuildContact(Contact, BuildReach, bPlan, Hit)) return;
    const auto Placement = PlacementAt(Hit, bPlan, Piece, Turns, FirstPersonCamera->GetComponentLocation());
    if (Placement.IsSet() && Placement->bClear)
        if (auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>()) Mode->AddPlan(*Placement);
}

void ASurvivalCharacter::ServerActOnPlan_Implementation(ASurvivalBuildChunk* Chunk, int32 Index,
    FSurvivalBuildPlacement Expected, FVector_NetQuantize10 Contact, bool bFinish)
{
    FHitResult Hit;
    auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    const FSurvivalPlanTarget Target{Chunk, Index};
    const auto* Plan = Target.GetPlan();
    bool bOK = false;
    if (HealthPoints > 0 && Mode && Plan && Plan->PieceIndex == Expected.PieceIndex &&
        Plan->Base.Equals(Expected.Base,.1) && Plan->FrameOffset.Equals(Expected.FrameOffset,.1) &&
        Plan->Rotation.Equals(Expected.Rotation,.001) && TraceBuildContact(Contact, InteractReach, true, Hit) &&
        Hit.GetActor() == Chunk && Chunk->GetPlanTarget(Hit).PlanIndex == Index)
    {
        if (!bFinish) Mode->RemovePlan(Target);
        else if (CanFinish(*Plan))
        {
            // The owning inventory has already reserved this exact blueprint cost.
            FSurvivalMaterials Reserved = Plan->GetPiece().Cost;
            bOK = Mode->FinishPlan(Target, Reserved);
        }
    }
    if (bFinish) ClientFieldResult(bOK, static_cast<uint8>(ESurvivalItem::None));
}

void ASurvivalCharacter::OpenRegionMap()
{
    CancelReloadGesture();
    if (HealthPoints <= 0 || bInventoryOpen || HasOpenContainer() || BikeWidget.IsValid()) return;
    if (auto* PC = Cast<APlayerController>(GetController()))
        if (auto* HUD = Cast<ASurvivalHUD>(PC->GetHUD()))
        {
            ReleaseTrigger();
            FieldDrawAt = -1;
            ReleaseAim();
            StopSprint();
            HUD->OpenRegionMap(*this);
        }
}

void ASurvivalCharacter::ServerShowFieldTool_Implementation(uint8 Item)
{
    if (!ReplicateFieldSelection(static_cast<ESurvivalItem>(Item)) && Item != static_cast<uint8>(ESurvivalItem::None)) return;
    VisibleFieldTool = Item;
    if (!IsLocallyControlled()) RefreshPrimitiveTool();
    ForceNetUpdate();
}

void ASurvivalCharacter::MulticastToolSwing_Implementation(uint8 Item)
{
    if (!IsLocallyControlled() && VisibleFieldTool == Item)
        ToolSwingStart = GetWorld()->GetTimeSeconds();
}

void ASurvivalCharacter::RefreshPrimitiveTool()
{
    const bool Local = IsLocallyControlled();
    const auto Item = Local ? GetHotbarItem(ActiveHotbarSlot) : static_cast<ESurvivalItem>(VisibleFieldTool);
    const uint8 Show = static_cast<uint8>(ReplicateFieldSelection(Item) && !bInventoryOpen && !bBuildMode && !MountedBike && HealthPoints > 0
        ? Item : ESurvivalItem::None);
    if (Local && LastRequestedTool != Show)
    {
        LastRequestedTool = Show;
        ServerShowFieldTool(Show);
    }
    const bool PowerKit=Item==ESurvivalItem::SolarKit || Item==ESurvivalItem::GeneratorKit;
    PrimitiveHandle->SetOnlyOwnerSee(!IsModernTool(Item) && !PowerKit);
    const bool bTool = PowerKit || IsModernTool(Item) || Item == ESurvivalItem::Hammer || Item == ESurvivalItem::StoneAxe || Item == ESurvivalItem::StoneSpear;
    const bool bShow = Consuming==ESurvivalItem::None && !MountedBike && bTool && !bInventoryOpen && !bBuildMode && HealthPoints > 0;
    const bool bShowChain = bShow && Item == ESurvivalItem::Chainsaw;
    UpperChain->SetVisibility(bShowChain);
    LowerChain->SetVisibility(bShowChain);
    PrimitiveHandle->SetRelativeRotation(FRotator::ZeroRotator);
    PrimitiveHandle->SetVisibility(bShow);
    PrimitiveHandle->SetHiddenInGame(!bShow);
    PrimitiveHead->SetVisibility(bShow && !PowerKit && !IsModernTool(Item));
    PrimitiveHead->SetHiddenInGame(!bShow || PowerKit || IsModernTool(Item));
    if (!bShow) return;
    const bool bSpear = Item == ESurvivalItem::StoneSpear;
    const bool bHammer = Item == ESurvivalItem::Hammer;
    const FName Hand(TEXT("RightHand"));
    if ((!Local || bThirdPerson) && GetMesh()->DoesSocketExist(Hand))
    {
        PrimitiveToolRoot->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, Hand);
    }
    else
    {
        PrimitiveToolRoot->AttachToComponent(WeaponSwayRoot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        PrimitiveToolRoot->SetRelativeLocation(FVector(39,20,-13));
    }
    if (PowerKit)
    {
        const auto Type=Item==ESurvivalItem::SolarKit ? EPowerUnit::Solar : EPowerUnit::Generator;
        PrimitiveHandle->EmptyOverrideMaterials();
        ASurvivalPower::ConfigureModel(Type,*PrimitiveHandle);
        const float CarryScale=Item==ESurvivalItem::SolarKit ? .40f : .55f;
        PrimitiveHandle->SetRelativeScale3D(PrimitiveHandle->GetRelativeScale3D()*CarryScale);
        PrimitiveHandle->SetRelativeLocation(PrimitiveHandle->GetRelativeLocation()*CarryScale);
        return;
    }
    PrimitiveHandle->SetRelativeLocation(FVector::ZeroVector);
    if (IsModernTool(Item))
    {
        const TCHAR* Name = FieldTool(Item).Mesh;
        if (bShowChain)
        {
            UpperChain->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Crossroads/FieldTools/Chainsaw/ChainUpper.ChainUpper")));
            LowerChain->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Art/Crossroads/FieldTools/Chainsaw/ChainLower.ChainLower")));
            if (const UStaticMesh* Teeth = UpperChain->GetStaticMesh())
            {
                ChainDirection = Teeth->GetBounds().Origin.GetSafeNormal2D();
                PrimitiveHandle->SetRelativeRotation(FRotator(0, -18. - ChainDirection.Rotation().Yaw, 0));
            }
        }
        const TCHAR* Asset = Local && !bThirdPerson ? TEXT("Held") : Name;
        const FString Path = FString::Printf(TEXT("/Game/Art/Crossroads/FieldTools/%s/%s.%s"), Name, Asset, Asset);
        PrimitiveHandle->EmptyOverrideMaterials();
        PrimitiveHandle->SetRelativeScale3D(FVector::OneVector);
        PrimitiveHandle->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *Path));
        return;
    }
    PrimitiveHandle->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
    PrimitiveHead->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, bSpear ? TEXT("/Engine/BasicShapes/Cone.Cone") :
        bHammer ? TEXT("/Engine/BasicShapes/Cube.Cube") : TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    PrimitiveHandle->SetRelativeScale3D(bSpear ? FVector(.032,.032,.96) : FVector(.038,.038,.36));
    PrimitiveHead->SetRelativeLocation(FVector(0,0,bSpear ? 52. : 17.));
    PrimitiveHead->SetRelativeScale3D(bSpear ? FVector(.06,.06,.17) : bHammer ? FVector(.15,.09,.08) : FVector(.18,.04,.13));
    if (auto* Wood = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Art/Crossroads/Building/M_CrossroadsTimber.M_CrossroadsTimber"), nullptr, LOAD_NoWarn))
        PrimitiveHandle->SetMaterial(0, Wood);
    if (auto* StoneMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Art/Crossroads/Surfaces/M_Concrete034.M_Concrete034"), nullptr, LOAD_NoWarn))
        PrimitiveHead->SetMaterial(0, StoneMaterial);
}
