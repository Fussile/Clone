#include "SurvivalWildlife.h"
#include "SurvivalCharacter.h"
#include "SurvivalSupplyCrate.h"
#include "SurvivalWorldState.h"
#include "Components/BoxComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

namespace
{
using namespace SurvivalFauna;
using I = ESurvivalItem;
constexpr I Products[]{I::RawMeat,I::AnimalFat,I::Bone,I::Hide,I::Fur,I::Antler,I::Feathers,I::Snakeskin,I::InfectedTissue};
static_assert(UE_ARRAY_COUNT(Products) == static_cast<int>(Harvest::Count));
bool IsBird(Species Kind) { return Kind==Species::Rooster || Kind==Species::Dove || Kind==Species::Bluebird || Kind==Species::Pigeon; }

bool FindFloor(UWorld& World, const FVector& Point, double Rise, double Drop, FHitResult& Hit, const AActor* Ignore)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(WildlifeFloor),false,Ignore);
    return World.LineTraceSingleByChannel(Hit,Point+FVector(0,0,Rise),Point-FVector(0,0,Drop),ECC_Visibility,Query)
        && Hit.ImpactNormal.Z>.65 && !Cast<APawn>(Hit.GetActor()) && !Cast<ASurvivalWildlife>(Hit.GetActor());
}
}

ASurvivalWildlife::ASurvivalWildlife()
{
    bReplicates=true;
    SetReplicateMovement(true);
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickInterval=.1f;
    Bounds=CreateDefaultSubobject<UBoxComponent>(TEXT("Body bounds"));
    SetRootComponent(Bounds);
    Bounds->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Figure=CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
    Figure->SetupAttachment(Bounds);
}

void ASurvivalWildlife::Populate(ASurvivalCharacter& Player)
{
    UWorld& World=*Player.GetWorld();
    int32 Alive=0;
    for (TActorIterator<ASurvivalWildlife> It(&World); It; ++It)
    {
        if (It->IsCarcass()) continue;
        if (FVector::DistSquared(It->GetActorLocation(),Player.GetActorLocation())>FMath::Square(15500.))
            It->Destroy();
        else ++Alive;
    }
    if (Alive>=10) return;
    const auto Type=static_cast<SurvivalFauna::Species>(FMath::RandHelper(static_cast<int>(SurvivalFauna::Species::Zombie)));
    const auto& P=Info(Type);
    for (int32 Attempt=0; Attempt<3; ++Attempt)
    {
        const float SpawnYaw = FMath::FRandRange(0.f, 360.f);
        const float SpawnDistance = FMath::FRandRange(2700.f, 6120.f);
        const FVector Offset = FVector::ForwardVector.RotateAngleAxis(SpawnYaw, FVector::UpVector) * SpawnDistance;
        FHitResult Floor;
        if (!FindFloor(World,Player.GetActorLocation()+Offset,1500,2400,Floor,nullptr)) continue;
        const AActor* Surface=Floor.GetActor();
        if (!Surface || (!Surface->ActorHasTag(TEXT("StructuralGround")) &&
            !Surface->GetClass()->GetName().Contains(TEXT("Landscape")))) continue;
        const auto* Climate=World.GetGameState<ASurvivalWorldState>();
        if (Climate && Climate->IsUnderWater(Floor.ImpactPoint)) continue;
        const FVector Half(P.Length*.5,P.Width*.5,P.Height*.5);
        const FTransform Pose(FRotator(0,FMath::FRandRange(-180.f,180.f),0),Floor.ImpactPoint+FVector(0,0,Half.Z+2));
        if (World.OverlapBlockingTestByChannel(Pose.GetLocation(),Pose.GetRotation(),ECC_Pawn,FCollisionShape::MakeBox(Half))) continue;
        auto* Animal=World.SpawnActorDeferred<ASurvivalWildlife>(StaticClass(),Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (Animal) { Animal->Kind=static_cast<uint8>(Type); Animal->FinishSpawning(Pose); }
        return;
    }
}

void ASurvivalWildlife::BeginPlay()
{
    Super::BeginPlay();
    Home=GetActorLocation();
    Health=Info(Species()).Health;
    // A small bird takes two knife strikes, a bear takes seven.
    CarcassHP=SurvivalFauna::CarcassHealth(Species());
    RefreshBody();
}

void ASurvivalWildlife::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ASurvivalWildlife,Kind);
    DOREPLIFETIME(ASurvivalWildlife,bDead);
    DOREPLIFETIME(ASurvivalWildlife,CarcassHP);
    DOREPLIFETIME(ASurvivalWildlife,bFlying);
    DOREPLIFETIME(ASurvivalWildlife,CorpseMesh);
}

void ASurvivalWildlife::RefreshBody()
{
    using K=SurvivalFauna::Species;
    const K Type=Species();
    const auto& P=Info(Type);

    TArray<USceneComponent*> PreviousParts;
    Figure->GetChildrenComponents(false,PreviousParts);
    for (auto* PartComponent : PreviousParts) PartComponent->DestroyComponent();
    const FVector Size(P.Length,P.Width,P.Height);
    const double Depth=bDead ? FMath::Min(Size.Y,Size.Z) : Size.Z;
    Bounds->SetBoxExtent(FVector(Size.X, bDead ? FMath::Max(Size.Y,Size.Z) : Size.Y, Depth)*.5);
    Figure->SetRelativeRotation(bDead && Type!=K::Zombie ? FRotator(0,0,90) : FRotator::ZeroRotator);
    if (Type==K::Zombie && !CorpseMesh) return;
    if (Type==K::Zombie)
    {
        auto* Body=NewObject<USkeletalMeshComponent>(this);
        AddInstanceComponent(Body);
        Body->SetupAttachment(Figure);
        Body->SetSkeletalMesh(CorpseMesh);
        Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const auto Box=CorpseMesh->GetBounds();
        const FRotator Rotation(Box.BoxExtent.Z > Box.BoxExtent.X ? 90. : 0.,0,0);
        const double Scale=Size.X/FMath::Max(1.,Box.BoxExtent.GetMax()*2.);
        Body->SetRelativeRotation(Rotation);
        Body->SetRelativeScale3D(FVector(Scale));
        Body->SetRelativeLocation(-Rotation.RotateVector(Box.Origin)*Scale);
        Body->RegisterComponent();
        return;
    }
    const bool Flight = bFlying && !bDead && IsBird(Type);
    const FString Asset = FString(ANSI_TO_TCHAR(P.Asset)) + (Flight ? TEXT("Flight") : TEXT(""));
    const FString Directory = TEXT("/Game/Art/Crossroads/Wildlife/") + Asset + TEXT("/");
    auto* Mesh = LoadObject<USkeletalMesh>(nullptr, *(Directory + TEXT("Body.Body")));
    auto* Move = LoadObject<UAnimSequence>(nullptr, *(Directory + TEXT("WildMove.WildMove")));
    if (!Mesh || !Move)
    {
        if (HasAuthority()) Destroy();
        return;
    }
    auto* Body = NewObject<USkeletalMeshComponent>(this);
    AddInstanceComponent(Body);
    Body->SetupAttachment(Figure);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetSkeletalMesh(Mesh);
    Body->RegisterComponent();
    Body->RefreshBoneTransforms(nullptr);
    const FVector Base = Body->GetSocketTransform(TEXT("AnimalBase"), RTS_Component).GetLocation();
    const FVector Nose = Body->GetSocketTransform(TEXT("AnimalNose"), RTS_Component).GetLocation() - Base;
    const FVector Up = Body->GetSocketTransform(TEXT("AnimalUp"), RTS_Component).GetLocation() - Base;
    const FQuat Facing = FRotationMatrix::MakeFromXZ(Nose, Up).ToQuat().Inverse();
    const double Scale = P.Length / FMath::Max(.01, Nose.Size());
    const FVector Offset = bDead ? FVector(0,0,-Size.Z*.5) : FVector(0,0,-Bounds->GetUnscaledBoxExtent().Z);
    Body->SetRelativeTransform(FTransform(Facing, Offset - Facing.RotateVector(Base*Scale), FVector(Scale)));
    if (!bDead) Body->PlayAnimation(Move,true);
}

void ASurvivalWildlife::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if (!HasAuthority() || bDead) return;
    auto* Player=Cast<ASurvivalCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
    if (!Player || Player->GetHealthPoints()<=0) return;
    const auto& P=Info(Species());
    const FVector Here=GetActorLocation(), Delta=Player->GetActorLocation()-Here;
    const double Now=GetWorld()->GetTimeSeconds();
    Alarm=FMath::Max(0.f,Alarm-Seconds);
    const bool Alert=Delta.SizeSquared()<FMath::Square(1050.) || Alarm>0;
    const bool Aggressive=P.Strike>0 && (Alarm>0 || Delta.SizeSquared()<FMath::Square(430.));
    if (Alert) Heading=Delta.GetSafeNormal2D()*(Aggressive ? 1. : -1.);
    else if (Now>=NextTurn)
    {
        NextTurn=Now+FMath::FRandRange(2.f,5.f);
        Heading=FVector::DistSquared2D(Here,Home)>FMath::Square(1100.) ? (Home-Here).GetSafeNormal2D() :
            FVector::ForwardVector.RotateAngleAxis(FMath::FRandRange(-180.f,180.f),FVector::UpVector);
    }
    if (Aggressive && Delta.Size2D()<P.Length*.5+55 && FMath::Abs(Delta.Z)<P.Height+80 && Now>=NextStrike)
    {
        FHitResult Contact;
        if (GetWorld()->LineTraceSingleByChannel(Contact,Here,Player->GetActorLocation(),ECC_Visibility,
            FCollisionQueryParams(SCENE_QUERY_STAT(AnimalBite),false,this)) && Contact.GetActor()!=Player) return;
        Player->TakeSurvivalDamage(P.Strike,true);
        NextStrike=Now+2.;
        return;
    }
    const FVector Ahead=Here+Heading*(P.Speed*(Alert ? 1. : .22)*Seconds);
    FHitResult Floor;
    if (!FindFloor(*GetWorld(),Ahead,40,360,Floor,this)) { NextTurn=0; return; }
    const bool Bird = IsBird(Species());
    const double Hover = Bird && Alert ? (Species()==SurvivalFauna::Species::Rooster ? 45. : 170.) : 0.;
    const double Height=Floor.ImpactPoint.Z+P.Height*.5+2.+Hover;
    if (FMath::Abs(Height-Here.Z)>55 && !Bird) { NextTurn=0; return; }
    const FVector Target(Ahead.X,Ahead.Y,FMath::FInterpConstantTo(Here.Z,Height,Seconds,280.));
    FHitResult Block;
    SetActorLocationAndRotation(Target,Heading.Rotation(),true,&Block);
    if (Block.bBlockingHit) NextTurn=0;
    const bool Airborne = Bird && GetActorLocation().Z - Floor.ImpactPoint.Z > P.Height*.5 + 12.;
    if (bFlying != Airborne)
    {
        bFlying = Airborne;
        RefreshBody();
        ForceNetUpdate();
    }
}

float ASurvivalWildlife::TakeDamage(float Amount,const FDamageEvent&,AController*,AActor*)
{
    if (!HasAuthority() || bDead || !FMath::IsFinite(Amount) || Amount<=0) return 0;
    const float Taken=FMath::Min(Amount,Health);
    Health-=Taken;
    Alarm=8;
    if (Health<=0) Settle();
    return Taken;
}

void ASurvivalWildlife::Settle()
{
    FHitResult Floor;
    const bool Grounded=FindFloor(*GetWorld(),GetActorLocation(),10,600,Floor,this);
    bDead=true;
    RefreshBody();
    if (Grounded) SetActorLocation(Floor.ImpactPoint+FVector(0,0,Bounds->GetScaledBoxExtent().Z+1));
    SetActorTickEnabled(false);
    SetLifeSpan(120.f);
    ForceNetUpdate();
}

void ASurvivalWildlife::LeaveZombieBody(USkeletalMeshComponent& Source,const FVector& Ground)
{
    const FTransform Pose(FRotator(0,Source.GetOwner()->GetActorRotation().Yaw,0),Ground+FVector(0,0,16));
    auto* Body=Source.GetWorld()->SpawnActorDeferred<ASurvivalWildlife>(StaticClass(),Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Body) return;
    Body->Kind=static_cast<uint8>(SurvivalFauna::Species::Zombie);
    Body->CorpseMesh=Source.GetSkeletalMeshAsset();
    Body->bDead=true;
    Body->FinishSpawning(Pose);
    Body->SetActorTickEnabled(false);
    Body->SetLifeSpan(120.f);
}

bool ASurvivalWildlife::CanHarvest(I Tool)
{
    return Tool==I::Knife || Tool==I::StoneAxe || Tool==I::Hatchet || Tool==I::FireAxe || Tool==I::Chainsaw;
}

FString ASurvivalWildlife::Prompt(I Tool) const
{
    const FString Name(ANSI_TO_TCHAR(Info(Species()).Name));
    if (!bDead) return Name;
    return Name + FString::Printf(TEXT(" carcass   %d HP   %s"), CarcassHP,
        CanHarvest(Tool) ? TEXT("[LMB] Harvest") : TEXT("Equip a hunting knife or axe"));
}

void ASurvivalWildlife::HarvestWith(ASurvivalCharacter& Player,I Tool)
{
    if (!HasAuthority() || IsActorBeingDestroyed() || !bDead || !CanHarvest(Tool)) return;
    if (!bCut)
    {
        CarcassHP = FMath::Max(0, CarcassHP - (Tool == I::Chainsaw ? 24 : 16));
        ForceNetUpdate();
        if (CarcassHP > 0) return;
        bCut=true;
        for (int32 N=0; N<UE_ARRAY_COUNT(Products); ++N)
        {
            const int32 Count=SurvivalFauna::Yield(Species(),static_cast<SurvivalFauna::Harvest>(N),Tool==I::Knife);
            if (Count>0) Remaining.Add({Products[N],Count});
        }
    }
    if (!Player.IsLocallyControlled())
    {
        TArray<FSurvivalLootSlot> Goods;
        for (const auto& Product : Remaining)
        {
            auto& Slot = Goods.AddDefaulted_GetRef();
            Slot.ItemId = static_cast<uint8>(Product.Item);
            Slot.Count = Product.Count;
        }
        Player.ClientReceiveLoot(Goods, INDEX_NONE, false);
        Destroy();
        return;
    }
    for (auto& Product : Remaining)
        Product.Count-=Player.CollectHarvest(Product.Item,Product.Count);
    FSurvivalLoot Overflow;
    for (const auto& Product : Remaining)
        if (int32* Stack=Overflow.StackCount(Product.Item)) *Stack=Product.Count;
    if (Overflow.IsEmpty()) Destroy();
    else if (ASurvivalSupplyCrate::DropHarvest(Player,GetActorLocation(),Overflow))
    {
        Player.FieldMessage(TEXT("Pack full. Remaining harvest is on the ground."));
        Destroy();
    }
}
