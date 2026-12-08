#include "SurvivalZombie.h"
#include "SurvivalThreat.h"
#include "SurvivalWildlife.h"
#include "SurvivalAcoustics.h"

#include "Animation/AnimSequence.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/HitResult.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "SurvivalBuildChunk.h"
#include "SurvivalCharacter.h"
#include "SurvivalWorldDoor.h"
#include "SurvivalSupplyCrate.h"
#include "Engine/DamageEvents.h"

namespace
{
constexpr double AttackReach = 115.0;
constexpr double AttackInterval = 1.35;
constexpr double StrikeInSourceClip = 0.84;
constexpr int32 StructureDamage = 18;
}

ASurvivalZombie::ASurvivalZombie()
{
    PrimaryActorTick.bCanEverTick = true;
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetCharacterMovement()->bRunPhysicsWithNoController = true;
    GetCharacterMovement()->bOrientRotationToMovement = true;
    GetCharacterMovement()->MaxWalkSpeed = 235.0f;
    bUseControllerRotationYaw = false;
}

ASurvivalZombie* ASurvivalZombie::SpawnOnGround(UWorld& World, const FVector& Around,
    EEncounterEnemy Kind, int32 Stage, bool bHorde,uint8 Armor)
{
    FHitResult Floor;
    const double Rise = bHorde ? 550.0 : 35.0;
    const double Drop = bHorde ? 40000.0 : 170.0;
    if (!World.LineTraceSingleByChannel(Floor, Around + FVector(0, 0, Rise),
            Around - FVector(0, 0, Drop), ECC_WorldStatic,
            FCollisionQueryParams(SCENE_QUERY_STAT(EncounterFloor), true))
        || Floor.ImpactNormal.Z < 0.7 || Cast<APawn>(Floor.GetActor()))
    {
        return nullptr;
    }

    const double HalfHeight = GetDefault<ASurvivalZombie>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FTransform Transform(FRotator(0, FMath::FRandRange(-180.f, 180.f), 0),
        Floor.ImpactPoint + FVector(0, 0, HalfHeight + 3.0));
    ASurvivalZombie* Enemy = World.SpawnActorDeferred<ASurvivalZombie>(StaticClass(), Transform,
        nullptr, nullptr, ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding);
    if (Enemy)
    {
        Enemy->EnemyKind = Kind;
        Enemy->ArmorMask=Kind==EEncounterEnemy::Hound ? 0 : Armor;
        Enemy->bIsRunner = Kind == EEncounterEnemy::Runner || Kind == EEncounterEnemy::Hound;
        Enemy->StageBonus = FMath::Clamp((Stage-1)/3,0,3);
        Enemy->AggroRange = bHorde ? 0.f : Kind == EEncounterEnemy::Hound ? 3000.f :
            Kind == EEncounterEnemy::Toxic ? 1400.f : 2100.f;
        Enemy->FinishSpawning(Transform);
    }
    return IsValid(Enemy) ? Enemy : nullptr;
}

void ASurvivalZombie::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ASurvivalZombie, ArmorMask, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ASurvivalZombie, EnemyKind, COND_InitialOnly);
}

void ASurvivalZombie::BeginPlay()
{
    Super::BeginPlay();
    NextVoice=GetWorld()->GetTimeSeconds()+FMath::FRandRange(2.f,10.f);
    Home = GetActorLocation();
    const bool bHound=EnemyKind==EEncounterEnemy::Hound;
    const bool bToxic=EnemyKind==EEncounterEnemy::Toxic;
    const auto& Profile=SurvivalThreat::Profiles[int(EnemyKind)];
    GetCharacterMovement()->MaxWalkSpeed=Profile.speed;
    Health=Profile.health+3*StageBonus;
    ContactDamage=Profile.strike+StageBonus;
    if (bHound || bToxic)
    {
        const FString VariantName = bHound ? TEXT("Hound") : TEXT("Toxic");
        const FString Folder = TEXT("/Game/Art/Crossroads/Enemies/") + VariantName + TEXT("/");
        const FString MeshName = TEXT("SK_") + VariantName;
        const FString ClipName = VariantName + TEXT("Loop");
        USkeletalMesh* Variant = LoadObject<USkeletalMesh>(nullptr, *(Folder + MeshName + TEXT(".") + MeshName));
        UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *(Folder + ClipName + TEXT(".") + ClipName));
        if (Variant && Clip)
        {
            UCapsuleComponent* Capsule = GetCapsuleComponent();
            if (bHound)
            {
                const float OldHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
                Capsule->SetCapsuleSize(32.f, 44.f);
                AddActorWorldOffset(FVector(0, 0, 44.f - OldHalfHeight));
                Home = GetActorLocation();
            }

            const FBox Bounds = Variant->GetBounds().GetBox();
            // Measured first-frame GLB landmarks are also a fallback on headless rigs.
            double Bottom = bToxic ? 0.03 : Bounds.Min.Z;
            double Height = bToxic ? 239.35 : Bounds.GetSize().Z;
            GetMesh()->SetSkeletalMesh(Variant);
            if (bToxic)
            {
                // Interchange can import the bind bounds and the animated rig at different scales.
                // Evaluate the actual idle pose in mesh space before anchoring it to the capsule.
                GetMesh()->PlayAnimation(Clip,true);
                GetMesh()->TickAnimation(0.f,false);
                GetMesh()->RefreshBoneTransforms();
                double Toe = TNumericLimits<double>::Max();
                double Crown = -TNumericLimits<double>::Max();
                for (int32 Index = 0; Index < GetMesh()->GetNumBones(); ++Index)
                {
                    const FName Bone = GetMesh()->GetBoneName(Index);
                    const FString Name = Bone.ToString();
                    if (Name.Contains(TEXT("Toe")))
                        Toe = FMath::Min(Toe,GetMesh()->GetBoneLocation(Bone,EBoneSpaces::ComponentSpace).Z);
                    else if (Name.Contains(TEXT("HeadTop")))
                        Crown = GetMesh()->GetBoneLocation(Bone,EBoneSpaces::ComponentSpace).Z;
                }
                if (Crown > Toe && FMath::IsFinite(Crown-Toe))
                {
                    Height = Crown-Toe;
                    Bottom = Toe;
                }
            }
            const double Scale = (bHound ? 85.0 : 180.0) / FMath::Max(0.001,Height);
            GetMesh()->SetRelativeScale3D(FVector(Scale));
            GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
            GetMesh()->SetRelativeLocation(FVector(0, 0, -Capsule->GetUnscaledCapsuleHalfHeight() - Scale * Bottom));
            IdleAnimation = Clip;
            WalkAnimation = Clip;
            FitArmor();
            UpdateLocomotion(false);
            return;
        }
    }

    USkeletalMesh* ZombieAsset = LoadObject<USkeletalMesh>(nullptr,
        TEXT("/Game/Art/Crossroads/StationZombie/SK_StationZombie.SK_StationZombie"), nullptr, LOAD_NoWarn);
    if (!ZombieAsset)
    {
        return;
    }
    USkeletalMeshComponent* Body = GetMesh();
    Body->SetSkeletalMesh(ZombieAsset);
    // The imported asset's static bounds can describe the unposed mesh in a different basis.
    // Use the prepared GLB's measured skinned reference height and floor in Unreal centimeters.
    const double ReferenceHeight = 131.1;
    const double ReferenceBottom = 1.3;
    const double Scale = 175.0 / ReferenceHeight;
    const double Bottom = ReferenceBottom * Scale;
    Body->SetRelativeScale3D(FVector(Scale));
    Body->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() - Bottom));
    Body->SetRelativeRotation(FRotator(0, -90, 0));
    IdleAnimation = LoadObject<UAnimSequence>(nullptr,
        TEXT("/Game/Art/Crossroads/StationZombie/StationZombieIdle.StationZombieIdle"));
    WalkAnimation = LoadObject<UAnimSequence>(nullptr,
        TEXT("/Game/Art/Crossroads/StationZombie/StationZombieWalk.StationZombieWalk"));
    AttackAnimation = LoadObject<UAnimSequence>(nullptr,
        TEXT("/Game/Art/Crossroads/StationZombie/StationZombieAttack.StationZombieAttack"));
    FitArmor();
    UpdateLocomotion(false);
}

int32 ASurvivalZombie::ThreatCost() const
{
    return SurvivalThreat::Member{int(EnemyKind),ArmorMask}.cost();
}

int32 ASurvivalZombie::ArmorAt(SurvivalImpact::Zone Zone) const
{
    if (Zone==SurvivalImpact::Zone::Torso && (ArmorMask&2)) return 2;
    return Zone==SurvivalImpact::Zone::Head && (ArmorMask&1) ? 1 : 0;
}

void ASurvivalZombie::FitArmor()
{
    if (!ArmorMask || GetNetMode()==NM_DedicatedServer || !IdleAnimation) return;
    auto* Body = GetMesh();
    Body->PlayAnimation(IdleAnimation, true);
    Body->TickAnimation(0.f, false);
    Body->RefreshBoneTransforms();
    const bool Toxic = EnemyKind == EEncounterEnemy::Toxic;
    // Interchange sanitizes punctuation differently on the two donor rigs.
    const auto Find = [Body](FString Key) -> FName {
        for (int32 I=0; I<Body->GetNumBones(); ++I)
        {
            const FName Bone = Body->GetBoneName(I);
            FString Name = Bone.ToString().Replace(TEXT("."), TEXT("_"));
            if (Name.EndsWith(Key)) return Bone;
        }
        return NAME_None;
    };
    const FName Head = Find(Toxic ? TEXT("Head_05") : TEXT("head_x_032"));
    const FName Spine = Find(Toxic ? TEXT("Spine2_03") : TEXT("spine_04_x_017"));
    const FName Hips = Find(Toxic ? TEXT("Spine_01") : TEXT("spine_01_x_014"));
    const FName Left = Find(Toxic ? TEXT("LeftArm_08") : TEXT("arm_stretch_l_025"));
    const FName Right = Find(Toxic ? TEXT("RightArm_012") : TEXT("arm_stretch_r_020"));
    if (Head.IsNone() || Spine.IsNone() || Hips.IsNone() || Left.IsNone() || Right.IsNone()) return;
    const FVector Shoulders = (Body->GetSocketLocation(Left)+Body->GetSocketLocation(Right))*.5;
    const FVector Across = Body->GetSocketLocation(Left)-Body->GetSocketLocation(Right);
    const FVector Up = Shoulders-Body->GetSocketLocation(Hips);
    const auto Attach = [&](const TCHAR* Asset, FName Anchor, bool Helmet)
    {
        const FString Path = FString::Printf(TEXT("/Game/Art/Equipment/%s/Tailored/SK_%s.SK_%s"),Asset,Asset,Asset);
        auto* Garment = LoadObject<USkeletalMesh>(nullptr, *Path);
        if (!Garment) return;
        const auto& Ref = Garment->GetRefSkeleton();
        const auto Point = [&](const TCHAR* Bone) {
            return Garment->GetComposedRefPoseMatrix(Ref.FindBoneIndex(FName(Bone))).GetOrigin();
        };
        const FVector SourceLeft = Point(TEXT("LeftArm")), SourceRight = Point(TEXT("RightArm"));
        const FVector SourceShoulders = (SourceLeft+SourceRight)*.5;
        const FQuat Bind = FRotationMatrix::MakeFromXZ(SourceLeft-SourceRight, SourceShoulders-Point(TEXT("Spine"))).ToQuat();
        const FQuat Pose = FRotationMatrix::MakeFromXZ(Across, Up).ToQuat()*Bind.Inverse();
        const double WidthScale = Across.Size()/FMath::Max(.01,FVector::Dist(SourceLeft,SourceRight));
        const FVector SourceCenter = Helmet ? Point(TEXT("Head")) : (SourceShoulders+Point(TEXT("Spine")))*.5;
        const FVector Center = Helmet ? Body->GetSocketLocation(Head) : (Shoulders+Body->GetSocketLocation(Hips))*.5;
        auto* Part = NewObject<USkeletalMeshComponent>(this);
        Part->SetupAttachment(Body,Anchor);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetSkeletalMesh(Garment);
        Part->SetRelativeTransform(FTransform(Pose,Center-Pose.RotateVector(SourceCenter*WidthScale),FVector(WidthScale))
            .GetRelativeTransform(Body->GetSocketTransform(Anchor)));
        Part->RegisterComponent();
    };
    if (ArmorMask&1) Attach(TEXT("mich_helmet_v1_full_setup_black"), Head, true);
    if (ArmorMask&2) Attach(TEXT("modern_tactical_vest_plate_carrier"), Spine, false);
}

void ASurvivalZombie::UpdateLocomotion(bool bMoving)
{
    UAnimSequence* Sequence = bMoving && WalkAnimation ? WalkAnimation.Get() : IdleAnimation.Get();
    if (!Sequence)
    {
        GetMesh()->SetPlayRate(0.0f);
        return;
    }
    if (ActiveAnimation.Get() != Sequence)
    {
        ActiveAnimation = Sequence;
        GetMesh()->PlayAnimation(Sequence, true);
    }
    const float Pace = bMoving && bIsRunner ? 1.65f : 1.0f;
    GetMesh()->SetPlayRate((IdleAnimation ? 1.0f : 0.48f) * Pace);
}

void ASurvivalZombie::ApplyAttack()
{
    FHitResult Hit;
    if (!ProbePath(GetActorLocation() + AttackDirection * AttackReach, Hit))
    {
        return;
    }
    if (ASurvivalBuildChunk* Chunk = Cast<ASurvivalBuildChunk>(Hit.GetActor()))
    {
        Chunk->DamageFinished(Hit, StructureDamage);
    }
    else if (ASurvivalWorldDoor* Door = Cast<ASurvivalWorldDoor>(Hit.GetActor()))
    {
        Door->TakeBreachDamage(StructureDamage);
    }
    else if (ASurvivalSupplyCrate* Prop = Cast<ASurvivalSupplyCrate>(Hit.GetActor()))
    {
        Prop->TakeDamage(StructureDamage, FDamageEvent{}, GetController(), this);
    }
    else if (ASurvivalCharacter* Target = Cast<ASurvivalCharacter>(Hit.GetActor()))
    {
        const float Threat=(EnemyKind==EEncounterEnemy::Toxic ? 1.8f : bIsRunner ? 1.3f : 1.f)+FMath::Min(StageBonus*.025f,.7f);
        const float ReachHeight=EnemyKind==EEncounterEnemy::Hound ? -.6f : FMath::FRandRange(-.7f,.8f);
        FVector Contact=Hit.ImpactPoint;
        Contact.Z=Target->GetActorLocation().Z+ReachHeight*Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        Target->ReceiveStrike(ContactDamage,SurvivalInjury::Source::Zombie,Contact,Threat);
    }
}

bool ASurvivalZombie::ProbePath(const FVector& Destination, FHitResult& Hit) const
{
    const FVector Start = GetActorLocation();
    // Test at torso height so minor floor steps do not masquerade as a blocked route.
    return GetWorld()->SweepSingleByChannel(Hit, Start, FVector(Destination.X, Destination.Y, Start.Z),
        FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(GetCapsuleComponent()->GetScaledCapsuleRadius()),
        FCollisionQueryParams(SCENE_QUERY_STAT(StationZombie), false, this));
}

bool ASurvivalZombie::IsPursuing(const ASurvivalCharacter& Player, double Now) const
{
    return Health > 0 && Now < SearchUntil && PursuedPlayer.Get() == &Player;
}

void ASurvivalZombie::RememberTarget(const ASurvivalCharacter& Target, double Now)
{
    if (Now>=SearchUntil && HasAuthority())
    {
        USurvivalAcoustics::WorldEvent(this,EnemyKind==EEncounterEnemy::Hound ? ESurvivalSound::HoundSnarl : ESurvivalSound::ZombieAlert,GetActorLocation());
        NextVoice=Now+4.;
    }
    PursuedPlayer = &Target;
    LastKnownLocation = Target.GetActorLocation();
    SearchUntil = Now + 8.0;
}

void ASurvivalZombie::UpdatePerception(double Now)
{
    if (Now < NextSenseTime)
    {
        return;
    }
    NextSenseTime = Now + 0.2;
    const ASurvivalCharacter* Nearest = nullptr;
    const double Range = AggroRange > 0.0f ? AggroRange : 10000.0;
    double BestDistance = FMath::Square(Range);
    for (TActorIterator<ASurvivalCharacter> It(GetWorld()); It; ++It)
    {
        if (It->GetHealthPoints() <= 0)
        {
            continue;
        }
        const double Distance = FVector::DistSquared(GetActorLocation(), It->GetActorLocation());
        if (Distance > BestDistance)
        {
            continue;
        }
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ZombiePerception), false, this);
        Query.AddIgnoredActor(*It);
        const FVector Eyes = GetActorLocation() + FVector(0, 0, 50);
        const FVector TargetPoint = It->GetActorLocation() + FVector(0, 0, 20);
        const double MovementNoise = It->GetVelocity().Size2D() > 650.0 ? 1300.0 : 550.0;
        const double HearingRange = EnemyKind == EEncounterEnemy::Hound ? 2.0 * MovementNoise : MovementNoise;
        const bool bHeard = It->GetVelocity().SizeSquared2D() > FMath::Square(150.0)
            && Distance <= FMath::Square(It->bIsCrouched ? HearingRange * .35 : HearingRange);
        // A crouched survivor outside the enemy's forward arc can watch an unaware group.
        const bool bInSight = !It->bIsCrouched || Distance < FMath::Square(220.) ||
            FVector::DotProduct(GetActorForwardVector(), (TargetPoint - Eyes).GetSafeNormal2D()) > .35;
        const bool bSeen = bInSight && !GetWorld()->LineTraceTestByChannel(Eyes, TargetPoint, ECC_Visibility, Query);
        if (AggroRange <= 0.0f || bHeard || bSeen)
        {
            Nearest = *It;
            BestDistance = Distance;
        }
    }
    if (Nearest)
    {
        RememberTarget(*Nearest, Now);
    }
}

FVector ASurvivalZombie::ChooseMoveDirection(const FVector& Desired)
{
    FHitResult Obstruction;
    for (const double Angle : {40.0, 70.0, 100.0, 135.0})
    {
        for (const double Side : {DetourSide, -DetourSide})
        {
            const FVector Option = Desired.RotateAngleAxis(Angle * Side, FVector::UpVector);
            if (!ProbePath(GetActorLocation() + Option * 105.0, Obstruction))
            {
                DetourSide = Side;
                return Option;
            }
        }
    }
    return FVector::ZeroVector;
}

void ASurvivalZombie::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Health <= 0)
    {
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (HasAuthority() && BurnRemaining>0.f)
    {
        const float Step=FMath::Min(BurnRemaining,DeltaSeconds);
        BurnRemaining-=Step;
        BurnFraction+=3.f*Step;
        const int32 Burn=FMath::FloorToInt(BurnFraction);
        BurnFraction-=Burn;
        if (Burn) { HitByShot(nullptr,Burn); if (Health<=0) return; }
    }
    UpdatePerception(Now);
    if (HasAuthority() && Now>=NextVoice)
    {
        const bool Alert=Now<SearchUntil;
        NextVoice=Now+(Alert ? FMath::FRandRange(4.f,8.f) : FMath::FRandRange(8.f,17.f));
        const auto Voice=EnemyKind==EEncounterEnemy::Hound ? ESurvivalSound::HoundSnarl :
            (FMath::RandBool() ? ESurvivalSound::ZombieIdleA : ESurvivalSound::ZombieIdleB);
        USurvivalAcoustics::WorldEvent(this,Voice,GetActorLocation(),bIsRunner ? 1.12f : .94f);
    }
    if (AttackImpactTime >= 0.0 && Now >= AttackImpactTime)
    {
        AttackImpactTime = -1.0;
        ApplyAttack();
    }
    if (AttackAnimation && Now < NextAttackTime)
    {
        return;
    }

    const bool bTracking = Now < SearchUntil;
    const FVector Destination = bTracking ? LastKnownLocation : Home;
    if (FVector::DistSquared2D(Destination, GetActorLocation()) < FMath::Square(bTracking ? 25.0 : 75.0))
    {
        UpdateLocomotion(false);
        return;
    }
    FHitResult Obstruction;
    const FVector Direction = (Destination - GetActorLocation()).GetSafeNormal2D();
    const bool bBlocked = ProbePath(GetActorLocation() + Direction * AttackReach, Obstruction);
    AActor* Blocker = bBlocked ? Obstruction.GetActor() : nullptr;
    const ASurvivalBuildChunk* Chunk = Cast<ASurvivalBuildChunk>(Blocker);
    const ASurvivalWorldDoor* Door = Cast<ASurvivalWorldDoor>(Blocker);
    if (bTracking && ((Chunk && Chunk->FindFinished(Obstruction))
        || (Door && !Door->IsBroken()) || Cast<ASurvivalSupplyCrate>(Blocker)
        || Cast<ASurvivalCharacter>(Blocker)))
    {
        GetCharacterMovement()->StopMovementImmediately();
        if (Now >= NextAttackTime)
        {
            USurvivalAcoustics::WorldEvent(this,EnemyKind==EEncounterEnemy::Hound ? ESurvivalSound::HoundSnarl : ESurvivalSound::ZombieAttack,GetActorLocation());
            AttackDirection = Direction;
            NextAttackTime = Now + AttackInterval;
            if (AttackAnimation)
            {
                SetActorRotation(Direction.Rotation());
                const double ClipLength = AttackAnimation->GetPlayLength();
                const double Rate = FMath::Max(1.0, ClipLength / AttackInterval);
                ActiveAnimation = AttackAnimation;
                GetMesh()->PlayAnimation(AttackAnimation.Get(), false);
                GetMesh()->SetPlayRate(static_cast<float>(Rate));
                AttackImpactTime = Now + FMath::Min(StrikeInSourceClip, ClipLength) / Rate;
            }
            else
            {
                UpdateLocomotion(false);
                ApplyAttack();
            }
        }
        return;
    }

    const FVector Move = bBlocked ? ChooseMoveDirection(Direction) : Direction;
    UpdateLocomotion(!Move.IsNearlyZero());
    if (!Move.IsNearlyZero())
    {
        AddMovementInput(Move, 1.0f, /*bForce=*/true);
    }
}

void ASurvivalZombie::HitByShot(ASurvivalCharacter* Shooter, int32 Damage)
{
    if (Health<=0 || Damage<=0) return;
    if (Shooter)
    {
        Shooter->RecordEnemyContact(this);
        RememberTarget(*Shooter, GetWorld()->GetTimeSeconds());
    }
    Health -= Damage;
    const double Now=GetWorld()->GetTimeSeconds();
    if (Health<=0 || Now>=NextPain)
    {
        USurvivalAcoustics::WorldEvent(this,Health<=0 ? ESurvivalSound::ZombieFall : ESurvivalSound::ZombieHurt,GetActorLocation());
        NextPain=Now+.65;
    }
    if (Health <= 0)
    {
        if (HasAuthority()) ASurvivalWildlife::LeaveZombieBody(*GetMesh(),
            GetActorLocation()-FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
        Destroy();
    }
}
