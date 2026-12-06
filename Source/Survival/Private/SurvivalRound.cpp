#include "SurvivalRound.h"
#include "SurvivalAcoustics.h"

#include "CollisionQueryParams.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/HitResult.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "SurvivalBuildChunk.h"
#include "SurvivalCharacter.h"
#include "SurvivalSupplyCrate.h"
#include "Kismet/GameplayStatics.h"
#include "SurvivalZombie.h"
#include "SurvivalResident.h"

ASurvivalRound::ASurvivalRound()
{
    Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
    SetRootComponent(Collision);
    Collision->InitSphereRadius(1.0f);
    Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Collision->SetCollisionObjectType(ECC_WorldDynamic);
    Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
    Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
    Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
    Collision->SetGenerateOverlapEvents(false);
    Collision->SetCanEverAffectNavigation(false);

    Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Flight"));
    Movement->SetUpdatedComponent(Collision);
    Movement->InitialSpeed = 9000.0f;
    Movement->Velocity = FVector::ForwardVector;
    Movement->bInitialVelocityInLocalSpace = true;
    Movement->bSweepCollision = true;
    Movement->ProjectileGravityScale = 0.5f;
    Movement->OnProjectileStop.AddDynamic(this, &ASurvivalRound::HandleImpact);
    InitialLifeSpan = 0.65f;
}

void ASurvivalRound::SetRifleRound(float BaseDamage)
{
    bRifleRound = true;
    RifleBaseDamage = BaseDamage;
    Movement->Velocity *= 1.8;
    SetLifeSpan(0.8f);
}

void ASurvivalRound::SetArrow(float Damage, float Speed)
{
    ArrowDamage = Damage;
    Movement->Velocity = GetActorForwardVector() * Speed;
    Movement->bRotationFollowsVelocity = true;
    Movement->ProjectileGravityScale = 1.f;
    SetLifeSpan(4.f);
    AttachArrowMesh();
}

void ASurvivalRound::AttachArrowMesh()
{
    auto* Shaft = NewObject<UStaticMeshComponent>(this);
    Shaft->SetupAttachment(Collision);
    Shaft->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
    Shaft->SetRelativeRotation(FRotator(90,0,0));
    Shaft->SetRelativeScale3D(FVector(.009,.009,.48));
    Shaft->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shaft->SetCanEverAffectNavigation(false);
    Shaft->RegisterComponent();
}

void ASurvivalRound::BeginPlay()
{
    Super::BeginPlay();
    // Only raider arrows replicate. Clients display the server flight and impact.
    if (!HasAuthority() && GetIsReplicated())
    {
        Movement->Deactivate();
        Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        AttachArrowMesh();
    }
    if (APawn* Shooter = GetInstigator())
    {
        Collision->IgnoreActorWhenMoving(Shooter, true);
    }
}

void ASurvivalRound::HandleImpact(const FHitResult& Hit)
{
    if (RaiderDamage > 0)
    {
        if (auto* Player = Cast<ASurvivalCharacter>(Hit.GetActor())) Player->ReceiveStrike(RaiderDamage, ArrowDamage>0 ? SurvivalInjury::Source::Arrow : bRifleRound ? SurvivalInjury::Source::Rifle : SurvivalInjury::Source::Handgun, Hit.ImpactPoint);
        else if (Hit.bBlockingHit) USurvivalAcoustics::WorldEvent(this,ESurvivalSound::ImpactStone,Hit.ImpactPoint);
        Destroy();
        return;
    }
    ASurvivalCharacter* Shooter = Cast<ASurvivalCharacter>(GetInstigator());
    bool bDamaged = false;
    bool bHitZombie = false;
    if (auto* NPC = Cast<ASurvivalResident>(Hit.GetActor()))
    {
        if (NPC->IsRaider() && GetNetMode() != NM_Client)
            bDamaged = UGameplayStatics::ApplyDamage(NPC, ArrowDamage > 0.f ? ArrowDamage : bRifleRound ? RifleBaseDamage : 32.f,
                GetInstigatorController(),this,nullptr) > 0.f;
    }
    else if (bResidentOnly)
    {
        Destroy();
        return;
    }
    else if (ASurvivalBuildChunk* Chunk = Cast<ASurvivalBuildChunk>(Hit.GetActor()))
    {
        FHitResult InstanceHit = Hit;
        const FSurvivalFinishedPiece* Piece = Chunk->FindFinished(InstanceHit);
        if (!Piece && Hit.GetComponent())
        {
            // Resolve an instance if the movement sweep reports only the instanced component.
            const FVector Offset = Hit.ImpactNormal * 3.0;
            if (Hit.GetComponent()->LineTraceComponent(InstanceHit, Hit.ImpactPoint + Offset,
                Hit.ImpactPoint - Offset, FCollisionQueryParams(SCENE_QUERY_STAT(RoundInstance))))
            {
                Piece = Chunk->FindFinished(InstanceHit);
            }
        }
        if (Piece)
        {
            bDamaged = Chunk->DamageFinished(InstanceHit, Piece->Placement.GetPiece().bStone ? (bRifleRound ? 9 : 4) : (bRifleRound ? 26 : 12));
        }
    }
    else if (ASurvivalZombie* Zombie = Cast<ASurvivalZombie>(Hit.GetActor()))
    {
        float Damage = ArrowDamage > 0.f ? ArrowDamage : bRifleRound ? RifleBaseDamage : 32.0f;
        if (Shooter && ArrowDamage <= 0.f)
        {
            const FSurvivalProgression& Progress = Shooter->GetProgression();
            Damage *= Progress.Effect(bRifleRound ? ETraining::Rifles : ETraining::Pistols);
            Damage *= Progress.Effect(bRifleRound ? ETraining::RifleTechnique : ETraining::PistolTechnique);
        }
        Zombie->HitByShot(Shooter, FMath::RoundToInt(Damage));
        bDamaged = true;
        bHitZombie = true;
    }

    else if (ASurvivalSupplyCrate* Object = Cast<ASurvivalSupplyCrate>(Hit.GetActor()))
    {
        bDamaged = UGameplayStatics::ApplyDamage(Object, ArrowDamage > 0.f ? ArrowDamage : bRifleRound ? RifleBaseDamage : 32.0f,
            GetInstigatorController(), this, nullptr) > 0.0f;
    }

    if (Hit.bBlockingHit) USurvivalAcoustics::WorldEvent(this,bHitZombie ? ESurvivalSound::Fist :
        ArrowDamage>0.f ? ESurvivalSound::Chop : ESurvivalSound::ImpactStone,Hit.ImpactPoint);

    if (bDamaged && Shooter)
    {
        if (ArrowDamage > 0.f) Shooter->NotifyFieldHit(bHitZombie, false);
        else Shooter->NotifyRoundHit(bHitZombie, bRifleRound);
    }
    Destroy();
}
