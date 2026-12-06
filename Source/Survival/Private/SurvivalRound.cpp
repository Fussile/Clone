#include "SurvivalRound.h"
#include "SurvivalAcoustics.h"

#include "CollisionQueryParams.h"
#include "Components/SphereComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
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
#include "SurvivalWildlife.h"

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

void ASurvivalRound::SetCartridge(ESurvivalItem Item)
{
    const FAmmoLoad* Ammo = FindAmmoLoad(Item);
    if (!Ammo) return;
    Cartridge = Item;
    // Arcade flight tuning in world units, shared by every gun that accepts this stack.
    constexpr float FlightScale[] = { 1.f, 1.08f, 1.55f, 1.8f, 1.65f, .95f };
    const float SpreadLoadScale = Ammo->Load == SurvivalImpact::Load::Buckshot ? .84f : 1.f;
    Movement->Velocity = GetActorForwardVector() * Movement->InitialSpeed * FlightScale[int(Ammo->Family)] * SpreadLoadScale;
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
    const auto* Load=FindAmmoLoad(Cartridge);
    const auto ImpactDamage=[&](int Armor,SurvivalImpact::Zone Zone)
    {
        float Base=ArrowDamage>0.f ? ArrowDamage : bRifleRound ? RifleBaseDamage : 32.f;
        if (ArrowDamage>0.f || !Load) return Base*(1.f-.23f*Armor);
        if (Shooter)
        {
            const auto& Progress=Shooter->GetProgression();
            Base*=Progress.Effect(bRifleRound ? ETraining::Rifles : ETraining::Pistols);
            Base*=Progress.Effect(bRifleRound ? ETraining::RifleTechnique : ETraining::PistolTechnique);
            Base*=Shooter->TemporaryWeaponProficiency();
        }
        return SurvivalImpact::Damage(Load->Family,Load->Load,Zone,Armor,Base);
    };
    const auto Region=[&](const ACharacter& Target)
    {
        const auto Local=Target.GetActorTransform().InverseTransformPosition(Hit.ImpactPoint);
        const auto* Capsule=Target.GetCapsuleComponent();
        return SurvivalImpact::Region(Local.Z/Capsule->GetUnscaledCapsuleHalfHeight(),FMath::Abs(Local.Y)/Capsule->GetUnscaledCapsuleRadius());
    };
    const bool Incendiary=ArrowDamage<=0.f && Load && SurvivalImpact::Burns(Load->Load);
    if (auto* NPC = Cast<ASurvivalResident>(Hit.GetActor()))
    {
        if (NPC->IsRaider() && GetNetMode() != NM_Client)
        {
            const auto Zone=Region(*NPC);
            if (Incendiary) NPC->Ignite();
            bDamaged=UGameplayStatics::ApplyDamage(NPC,ImpactDamage(NPC->ArmorAt(Zone),Zone),GetInstigatorController(),this,nullptr)>0.f;
        }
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
        const auto Zone=Region(*Zombie);
        const float Damage=ImpactDamage(Zombie->ArmorAt(Zone),Zone);
        if (Incendiary) Zombie->Ignite();
        Zombie->HitByShot(Shooter, FMath::RoundToInt(Damage));
        bDamaged = true;
        bHitZombie = true;
    }

    else if (auto* Animal = Cast<ASurvivalWildlife>(Hit.GetActor()))
    {
        bDamaged = UGameplayStatics::ApplyDamage(Animal, ImpactDamage(0,SurvivalImpact::Zone::Torso),
            GetInstigatorController(),this,nullptr)>0.f;
    }
    else if (ASurvivalSupplyCrate* Object = Cast<ASurvivalSupplyCrate>(Hit.GetActor()))
    {
        bDamaged = UGameplayStatics::ApplyDamage(Object, ArrowDamage > 0.f ? ArrowDamage : bRifleRound ? RifleBaseDamage : 32.0f,
            GetInstigatorController(), this, nullptr) > 0.0f;
    }

    if (Load && Load->Load==SurvivalImpact::Load::APIHE && ArrowDamage<=0 && HasAuthority())
    {
        TArray<FOverlapResult> Nearby;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(GameImpactBurst),false,this);
        Query.AddIgnoredActor(GetInstigator());
        Query.AddIgnoredActor(Hit.GetActor());
        const FVector Center=Hit.ImpactPoint+Hit.ImpactNormal*3.;
        GetWorld()->OverlapMultiByObjectType(Nearby,Center,FQuat::Identity,FCollisionObjectQueryParams(ECC_Pawn),FCollisionShape::MakeSphere(140.f),Query);
        TSet<AActor*> Seen;
        for (const auto& Overlap:Nearby)
        {
            auto* Actor=Overlap.GetActor();
            if (!Actor || Seen.Contains(Actor)) continue;
            Seen.Add(Actor);
            FHitResult Block;
            if (GetWorld()->LineTraceSingleByChannel(Block,Center,Actor->GetActorLocation(),ECC_Visibility,Query) && Block.GetActor()!=Actor) continue;
            if (auto* Enemy=Cast<ASurvivalZombie>(Actor)) Enemy->HitByShot(Shooter,12);
            else if (auto* Raider=Cast<ASurvivalResident>(Actor); Raider && Raider->IsRaider())
                UGameplayStatics::ApplyDamage(Raider,12,GetInstigatorController(),this,nullptr);
        }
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
