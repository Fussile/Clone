#include "SurvivalResident.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "SurvivalAcoustics.h"
#include "SurvivalCharacter.h"
#include "SurvivalSupplyCrate.h"
#include "SurvivalRound.h"
#include "LandscapeProxy.h"

namespace
{
struct FResidentLook
{
    const TCHAR* Name;
    const TCHAR* Prop;
};
constexpr FResidentLook Looks[] = {
    {TEXT("Elisa Reed | Seeds and provisions"), nullptr},
    {TEXT("Maja Velez | Salvage mechanic"), nullptr},
    {TEXT("Katia Vale | Field medic"), nullptr},
    {TEXT("Paz Bell | Ferry pilot and outfitter"), nullptr},
    {TEXT("Asha Morse | Radio repair"), nullptr},
    {TEXT("Rowan Pike | Leatherworker"), nullptr},
    {TEXT("Raider | Bolt rifle"), TEXT("WoodenBolt")},
    {TEXT("Raider | Pistol"), TEXT("Makarov/OpticSurface")},
    {TEXT("Raider | Bow"), TEXT("WoodenBow/FieldHands")},
    {TEXT("Raider | Blade"), TEXT("Knife/FieldHands")},
};
constexpr const TCHAR* Traders[] = {TEXT("Ellis"), TEXT("Mack"), TEXT("Kit"), TEXT("Pax"), TEXT("Ash"), TEXT("Rowan")};
constexpr const TCHAR* Raiders[] = {TEXT("Hood"), TEXT("Brick"), TEXT("Track")};
UStaticMesh* Gear(const TCHAR* Name)
{
    return LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Art/Equipment/%s/SM_%s.SM_%s"),Name,Name,Name));
}
}

ASurvivalResident::ASurvivalResident()
{
    bReplicates = true;
    SetReplicateMovement(true);
    AutoPossessAI = EAutoPossessAI::Disabled;
    PrimaryActorTick.bCanEverTick = true;
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetCharacterMovement()->bRunPhysicsWithNoController = true;
    GetCharacterMovement()->MaxWalkSpeed = 240.f;
    bUseControllerRotationYaw = false;
}

ASurvivalResident* ASurvivalResident::SpawnAt(UWorld& World, FVector At, int32 Look, uint8 Outfit, int32 Stage, int32 SavedHealth)
{
    if (Look < 0 || Look >= UE_ARRAY_COUNT(Looks)) return nullptr;
    // Retry neighbouring clear ground when a tree or a parked prop occupies a slot.
    for (FVector Offset : {FVector::ZeroVector, FVector(160,-130,0), FVector(-170,150,0), FVector(0,350,0)})
    {
        const FVector Base = At + Offset;
        FHitResult Ground;
        if (!World.LineTraceSingleByChannel(Ground, Base+FVector(0,0,450), Base-FVector(0,0,550), ECC_WorldStatic)
            || Ground.ImpactNormal.Z < .72 || !Cast<ALandscapeProxy>(Ground.GetActor())) continue;
        const double HalfHeight = GetDefault<ASurvivalResident>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const FTransform Pose(FRotator(0, 90, 0), Ground.ImpactPoint + FVector(0,0,HalfHeight+2));
        auto* NPC = World.SpawnActorDeferred<ASurvivalResident>(StaticClass(), Pose, nullptr, nullptr,
            ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding);
        if (!NPC) continue;
        NPC->Identity = Look;
        NPC->OutfitIndex = Outfit;
        NPC->Tier = FMath::Clamp(Stage,1,7);
        NPC->Health = SavedHealth > 0 ? SavedHealth : 115 + 6 * (NPC->Tier-1);
        NPC->FinishSpawning(Pose);
        if (IsValid(NPC)) return NPC;
    }
    return nullptr;
}

void ASurvivalResident::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ASurvivalResident, Identity, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ASurvivalResident, OutfitIndex, COND_InitialOnly);
}

FString ASurvivalResident::Description() const { return UsesFists() ? TEXT("Raider | Brawler") : Looks[Identity].Name; }

FString ASurvivalResident::Greeting() const
{
    static constexpr const TCHAR* Lines[] = {
        TEXT("I keep one jar from every harvest. If we eat the seed now, we eat nothing next spring."),
        TEXT("You can tell which cars were still running when the road closed. Someone took the battery out of every one."),
        TEXT("Clean end of the bench is for dressings. Anything you brought in from the road goes at the other end."),
        TEXT("The ferry stopped running. People still turn up here with their bags packed."),
        TEXT("I leave the set on after sundown. Last week somebody answered from across the lake."),
        TEXT("That patch on my sleeve was a saddlebag once. Good leather gets a second job.")
    };
    return IsRaider() ? FString() : FString(Lines[Identity]);
}

void ASurvivalResident::FitPart(UStaticMesh* Asset, FName Bone, FVector Dimensions, FVector Offset)
{
    if (!Asset || !GetMesh()->DoesSocketExist(Bone)) return;
    auto* Part = NewObject<UStaticMeshComponent>(this);
    Part->SetStaticMesh(Asset);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetCanEverAffectNavigation(false);
    Part->RegisterComponent();
    const auto Bounds = Asset->GetBounds();
    const FVector Size = (2.*Bounds.BoxExtent).ComponentMax(FVector(.01));
    const bool bWeapon = Bone == TEXT("RightHand");
    const FVector Scale = bWeapon ? FVector(Dimensions.GetMax()/Size.GetMax()) : Dimensions/Size;
    const FQuat Rotation = bWeapon && Size.Y > Size.X && Size.Y > Size.Z ?
        GetActorQuat()*FRotator(0,-90,0).Quaternion() : GetActorQuat();
    Part->SetWorldTransform(FTransform(Rotation,GetMesh()->GetSocketLocation(Bone) + GetActorQuat().RotateVector(Offset)
        - Rotation.RotateVector(Bounds.Origin*Scale),Scale));
    Part->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepWorldTransform, Bone);
}

void ASurvivalResident::BeginPlay()
{
    Super::BeginPlay();
    Home = PatrolGoal = GetActorLocation();
    if (!IsRaider()) SetActorTickEnabled(false);
    if (GetNetMode() == NM_DedicatedServer) return;
    const FString Model = IsRaider() ? Raiders[OutfitIndex % UE_ARRAY_COUNT(Raiders)] : Traders[Identity];
    const FString Folder = TEXT("/Game/Art/Crossroads/Residents/") + Model + TEXT("/");
    auto* Body = LoadObject<USkeletalMesh>(nullptr, *(Folder+TEXT("Body.Body")));
    if (!Body) return;
    GetMesh()->SetSkeletalMesh(Body);
    GetMesh()->SetRelativeRotation(FRotator(0,-90,0));
    Idle = LoadObject<UAnimSequence>(nullptr,*(Folder+TEXT("ResidentIdle.ResidentIdle")));
    if (IsRaider()) Walk = LoadObject<UAnimSequence>(nullptr,*(Folder+TEXT("ResidentWalk.ResidentWalk")));
    if (Idle) GetMesh()->PlayAnimation(Idle,true);
    GetMesh()->TickAnimation(0.f,false);
    GetMesh()->RefreshBoneTransforms();
    // Some imports store centimetre joints under a scaled root. Measure the evaluated pose.
    const auto Bounds = Body->GetBounds();
    double Bottom = Bounds.Origin.Z - Bounds.BoxExtent.Z;
    double Height = Bounds.BoxExtent.Z * 2.;
    if (GetMesh()->GetBoneIndex(TEXT("Head")) != INDEX_NONE)
    {
        const double Head = GetMesh()->GetSocketTransform(TEXT("Head"), RTS_Component).GetLocation().Z;
        double Foot = Head;
        for (int32 Index = 0; Index < GetMesh()->GetNumBones(); ++Index)
        {
            const FName Bone = GetMesh()->GetBoneName(Index);
            if (Bone.ToString().Contains(TEXT("Foot")) || Bone.ToString().Contains(TEXT("Toe")))
                Foot = FMath::Min(Foot, GetMesh()->GetSocketTransform(Bone, RTS_Component).GetLocation().Z);
        }
        if (Head > Foot + UE_SMALL_NUMBER)
        {
            Height = (Head - Foot) / .90;
            Bottom = Foot - .015 * Height;
        }
    }
    const double Scale = (172. + (Identity % 4) * 2.) / FMath::Max(UE_DOUBLE_SMALL_NUMBER, Height);
    GetMesh()->SetRelativeScale3D(FVector(Scale));
    GetMesh()->SetRelativeLocation(FVector(0,0,-GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() - Bottom * Scale));
    const auto& Style = Looks[Identity];
    if (Identity == 4 || (IsRaider() && OutfitIndex == 5))
        FitPart(Gear(TEXT("mich_helmet_v1_full_setup_black")),TEXT("Head"),{28,25,19},{0,0,16});
    if (Identity == 1 || (IsRaider() && OutfitIndex%4 == 1))
        FitPart(Gear(TEXT("modern_tactical_vest_plate_carrier")),TEXT("Spine1"),{35,47,43},{0,0,4});
    else if (Identity == 4 || (IsRaider() && OutfitIndex%4 == 2))
        FitPart(Gear(TEXT("body_armor_flak_jacket_remaster_pack")),TEXT("Spine1"),{35,47,43},{0,0,4});
    if (Identity == 2 || Identity == 5 || (IsRaider() && OutfitIndex%4 != 1))
        FitPart(Gear(TEXT("police_sam_browne_gun_belt")),TEXT("Hips"),{32,42,9},{0,0,2});
    if (Style.Prop && !UsesFists())
    {
        const FString Path = FString::Printf(TEXT("/Game/Art/Crossroads/Arsenal/%s/World.World"),Style.Prop);
        constexpr double Lengths[] = {112,18,95,24};
        FitPart(LoadObject<UStaticMesh>(nullptr,*Path),TEXT("RightHand"),FVector(Lengths[Identity-6]),{8,0,0});
    }
}

bool ASurvivalResident::CanSee(const ASurvivalCharacter& Player) const
{
    FHitResult Hit;
    return !GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation()+FVector(0,0,44), Player.GetActorLocation(),
        ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(RaiderSight),false,this)) || Hit.GetActor() == &Player;
}

void ASurvivalResident::StepAI(double Now)
{
    DesiredMove = FVector::ZeroVector;
    constexpr double Territory = 5600.;
    ASurvivalCharacter* Target = nullptr;
    double Best = FMath::Square(3400.);
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* Player = It->IsValid() ? Cast<ASurvivalCharacter>(It->Get()->GetPawn()) : nullptr;
        if (!Player || Player->GetHealthPoints() <= 0 || FVector::DistSquared2D(Home,Player->GetActorLocation()) > FMath::Square(Territory)) continue;
        const double D = FVector::DistSquared(GetActorLocation(),Player->GetActorLocation());
        if (D < Best && CanSee(*Player)) { Target = Player; Best = D; }
    }
    FVector Goal = Home;
    if (Target)
    {
        Goal = Target->GetActorLocation();
        if (LastTarget.Get() != Target) ReadyAt = FMath::Max(ReadyAt, Now+1.5);
        LastTarget = Target;
        constexpr double Reach[] = {3000.,1900.,1600.,145.};
        if (Best <= FMath::Square(Reach[Identity-6]))
        {
            SetActorRotation((Goal-GetActorLocation()).GetSafeNormal2D().Rotation());
            if (Now >= ReadyAt)
            {
                constexpr double Delay[] = {3.8,2.4,3.3,1.8};
                ReadyAt = Now+Delay[Identity-6];
                const auto Sound = Identity==6 ? ESurvivalSound::RaiderBolt : Identity==7 ? ESurvivalSound::RaiderPistol :
                    Identity==8 ? ESurvivalSound::BowLoose : ESurvivalSound::Fist;
                USurvivalAcoustics::WorldEvent(this,Sound,GetActorLocation());
                constexpr int32 Damage[] = {16,10,12,11};
                const int32 HitDamage = Damage[Identity-6]+Tier-1;
                if (Identity == 9)
                {
                    const FVector Contact=Goal+FVector(0,0,FMath::FRandRange(-.70f,.85f)*Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
                    Target->ReceiveStrike(HitDamage, UsesFists() ? SurvivalInjury::Source::Blunt : SurvivalInjury::Source::Sharp,Contact);
                }
                else
                {
                    const FVector Muzzle = GetActorLocation()+FVector(0,0,44);
                    FVector Aim = Goal-Muzzle;
                    const bool bBow = Identity == 8;
                    const float Speed = bBow ? 3300.f : 9000.f;
                    const double Flight = Aim.Size()/Speed;
                    Aim.Z -= .5*GetWorld()->GetGravityZ()*(bBow ? 1. : .5)*Flight*Flight;
                    // Dispersion is applied to the physical projectile. Cover and movement can interrupt a shot.
                    const double Spread = FMath::DegreesToRadians((bBow ? 2.7 : 2.2)-.16*Tier);
                    const FVector Dir = FMath::VRandCone(Aim.GetSafeNormal(),Spread);
                    const FTransform Shot(Dir.Rotation(),Muzzle);
                    auto* Round = GetWorld()->SpawnActorDeferred<ASurvivalRound>(ASurvivalRound::StaticClass(),Shot,
                        this,this,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
                    if (Round)
                    {
                        Round->SetRaiderDamage(HitDamage,Identity==6);
                        if (bBow)
                        {
                            Round->SetReplicates(true);
                            Round->SetReplicateMovement(true);
                        }
                        Round->FinishSpawning(Shot);
                        if (bBow) Round->SetArrow(HitDamage,Speed);
                    }
                }
            }
            return;
        }
    }
    else
    {
        LastTarget.Reset();
        if (Now >= ChoosePatrolAt)
        {
            const FVector Offset = FVector::ForwardVector.RotateAngleAxis(FMath::FRandRange(-180.f,180.f),FVector::UpVector);
            PatrolGoal = Home + Offset*FMath::FRandRange(350.f,1450.f);
            ChoosePatrolAt = Now+FMath::FRandRange(6.f,13.f);
        }
        Goal = PatrolGoal;
    }
    if (FVector::DistSquared2D(Goal,GetActorLocation()) < FMath::Square(95.)) return;
    const FVector Forward = (Goal-GetActorLocation()).GetSafeNormal2D();
    for (double Angle : {0.,50.,-50.,85.,-85.})
    {
        const FVector Dir = Forward.RotateAngleAxis(Angle,FVector::UpVector);
        const FVector Ahead = GetActorLocation()+Dir*120;
        if (FVector::DistSquared2D(Home,Ahead)>FMath::Square(Territory) && FVector::DotProduct(Dir,Home-GetActorLocation())<=0.) continue;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(RaiderPath),false,this);
        if (GetWorld()->LineTraceTestByChannel(GetActorLocation(),Ahead,ECC_Visibility,Query) ||
            !GetWorld()->LineTraceTestByChannel(Ahead,Ahead-FVector(0,0,195),ECC_WorldStatic,Query)) continue;
        SetActorRotation(Dir.Rotation());
        DesiredMove = Dir;
        break;
    }
}

void ASurvivalResident::Tick(float Dt)
{
    Super::Tick(Dt);
    if (HasAuthority() && IsRaider())
    {
        const double Now = GetWorld()->GetTimeSeconds();
        if (BurnRemaining>0.f)
        {
            const float Step=FMath::Min(BurnRemaining,Dt);
            BurnRemaining-=Step;
            BurnFraction+=3.f*Step;
            const int32 Burn=FMath::FloorToInt(BurnFraction);
            BurnFraction-=Burn;
            if (Burn) { TakeDamage(Burn,FDamageEvent{},nullptr,nullptr); if (Health<=0) return; }
        }
        if (Now >= NextDecision)
        {
            StepAI(Now);
            NextDecision = Now+.18;
        }
        if (!DesiredMove.IsNearlyZero()) AddMovementInput(DesiredMove,1.f,true);
    }
    const bool bMoving = GetVelocity().SizeSquared2D() > 100.;
    if (bWalking != bMoving && Walk && Idle)
    {
        bWalking = bMoving;
        GetMesh()->PlayAnimation(bMoving ? Walk.Get() : Idle.Get(),true);
    }
}

float ASurvivalResident::TakeDamage(float Damage, const FDamageEvent&, AController*, AActor*)
{
    if (!HasAuthority() || !IsRaider() || Health <= 0 || Damage <= 0.f) return 0.f;
    const int32 Applied = FMath::Min(Health,FMath::RoundToInt(Damage));
    Health -= Applied;
    if (Health == 0)
    {
        FSurvivalLoot Loot;
        Loot.Items.Cloth = 1;
        if (Identity==6) Loot.Items.RifleRounds = 2;
        else if (Identity==7) Loot.Items.Rounds = 4;
        else if (Identity==8) Loot.Items.Arrows = 3;
        else Loot.Items.Bandages = 1;
        ASurvivalSupplyCrate::Drop(*this,Loot);
        Destroy();
    }
    return Applied;
}
