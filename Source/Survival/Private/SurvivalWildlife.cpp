#include "SurvivalWildlife.h"
#include "SurvivalCharacter.h"
#include "SurvivalWorldState.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

namespace
{
using namespace SurvivalFauna;
using I = ESurvivalItem;
constexpr I Products[]{I::RawMeat,I::AnimalFat,I::Bone,I::Hide,I::Fur,I::Antler,I::Feathers,I::Snakeskin,I::InfectedTissue};
static_assert(UE_ARRAY_COUNT(Products) == static_cast<int>(Harvest::Count));
bool IsBird(Species Kind) { return Kind==Species::Chicken || Kind==Species::Crow || Kind==Species::Pheasant; }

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
        const float SpawnDistance = FMath::FRandRange(2700.f, 6900.f);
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
    RefreshBody();
}

void ASurvivalWildlife::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ASurvivalWildlife,Kind);
    DOREPLIFETIME(ASurvivalWildlife,bDead);
    DOREPLIFETIME(ASurvivalWildlife,CorpseMesh);
}

void ASurvivalWildlife::RefreshBody()
{
    using K=SurvivalFauna::Species;
    const K Type=Species();
    const auto& P=Info(Type);
    Legs.Reset();
    Wings.Reset();
    TArray<USceneComponent*> PreviousParts;
    Figure->GetChildrenComponents(false,PreviousParts);
    for (auto* PartComponent : PreviousParts) PartComponent->DestroyComponent();
    const FVector Size(P.Length,P.Width,P.Height);
    const double Depth=bDead ? FMath::Min(Size.Y,Size.Z) : Size.Z;
    Bounds->SetBoxExtent(FVector(Size.X, bDead ? FMath::Max(Size.Y,Size.Z) : Size.Y, Depth)*.5);
    Figure->SetRelativeRotation(bDead && Type!=K::Zombie ? FRotator(0,0,90) : FRotator::ZeroRotator);
    if (Type==K::Zombie && CorpseMesh)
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
    UStaticMesh* Sphere=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    const FLinearColor Coat=Type==K::Crow ? FLinearColor(.045,.05,.065) : Type==K::Bear ? FLinearColor(.14,.08,.045) :
        Type==K::Chicken ? FLinearColor(.85,.76,.59) : Type==K::Snake ? FLinearColor(.22,.27,.12) :
        Type==K::Cougar ? FLinearColor(.64,.43,.24) : FLinearColor(.38,.26,.17);
    const auto Part=[&](FVector Pos,FVector Shape,FLinearColor Color,FRotator Angle=FRotator::ZeroRotator)
    {
        auto* PartMesh=NewObject<UStaticMeshComponent>(this);
        AddInstanceComponent(PartMesh);
        PartMesh->SetupAttachment(Figure);
        PartMesh->SetStaticMesh(Sphere);
        PartMesh->SetRelativeLocation(Pos*Size);
        PartMesh->SetRelativeScale3D(Shape*Size/100.);
        PartMesh->SetRelativeRotation(Angle);
        PartMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (auto* Mat=PartMesh->CreateDynamicMaterialInstance(0)) Mat->SetVectorParameterValue(TEXT("Color"),Color);
        PartMesh->RegisterComponent();
        return PartMesh;
    };
    if (Type==K::Snake)
    {
        for (int N=0; N<6; ++N)
            Part({-.40+N*.15,.18*FMath::Sin(N*1.55),0},{.24,N==5 ? .52 : .36,.58},Coat);
        return;
    }
    const bool Bird=IsBird(Type);
    Part({-.07,0,.01},{.75,.88,.54},Coat);
    Part({.34,0,.23},{.28,.56,.33},Coat);
    Part({.46,0,.20},{.17,.32,.13},Bird ? FLinearColor(.75,.52,.13) : Coat);
    for (int Side : {-1,1})
    {
        Legs.Add(Part({Bird ? .02 : .21,Side*.23,-.28},{.10,.14,.43},Coat));
        if (!Bird) Legs.Add(Part({-.29,Side*.23,-.28},{.11,.16,.44},Coat));
        if (Bird) Wings.Add(Part({-.10,Side*.39,.03},{.56,.27,.35},Coat));
        if (Type==K::Boar) Part({.44,Side*.15,.19},{.05,.08,.17},{.84f,.78f,.60f},FRotator(25,0,0));
        if (!Bird) Part({.30,Side*.16,.40},{.09,.18,.19},Coat);
        if (Type==K::Elk)
        {
            Part({.27,Side*.23,.48},{.05,.10,.32},{.65,.53,.38},FRotator(-25,0,Side*28));
            Part({.23,Side*.28,.52},{.12,.08,.09},{.65,.53,.38});
        }
    }
    if (Type==K::Chicken) Part({.35,0,.43},{.16,.10,.16},{.67,.06,.03});
    if (Type==K::Cougar || Type==K::Coyote || Bird)
        Part({-.44,0,.05},{.36,.17,.15},Coat,FRotator(-18,0,0));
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
    const double Hover=Species()==SurvivalFauna::Species::Crow && Alert ? 170. : 0.;
    const double Height=Floor.ImpactPoint.Z+P.Height*.5+2.+Hover;
    if (FMath::Abs(Height-Here.Z)>55 && Species()!=SurvivalFauna::Species::Crow) { NextTurn=0; return; }
    const FVector Target(Ahead.X,Ahead.Y,FMath::FInterpConstantTo(Here.Z,Height,Seconds,280.));
    FHitResult Block;
    SetActorLocationAndRotation(Target,Heading.Rotation(),true,&Block);
    if (Block.bBlockingHit) NextTurn=0;
    const double Travel=FVector::Dist2D(Here,GetActorLocation());
    StridePhase=FMath::Fmod(StridePhase+float(Travel/FMath::Max(10.,P.Length*.20)),2.f*PI);
    const float Swing=FMath::Sin(StridePhase)*(Alert ? 28.f : 14.f);
    for (int32 Index=0; Index<Legs.Num(); ++Index)
        if (Legs[Index].IsValid())
            Legs[Index]->SetRelativeRotation(FRotator(Index==0 || Index==3 ? Swing : -Swing,0,0));
    for (int32 Index=0; Index<Wings.Num(); ++Index)
        if (Wings[Index].IsValid())
            Wings[Index]->SetRelativeRotation(FRotator(0,0,Hover>0 ? (Index==0 ? Swing : -Swing) : 0.f));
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
    SetLifeSpan(900.f);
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
    Body->SetLifeSpan(900.f);
}

bool ASurvivalWildlife::CanHarvest(I Tool)
{
    return Tool==I::Knife || Tool==I::StoneAxe || Tool==I::Hatchet || Tool==I::FireAxe || Tool==I::Chainsaw;
}

FString ASurvivalWildlife::Prompt(I Tool) const
{
    const FString Name(ANSI_TO_TCHAR(Info(Species()).Name));
    if (!bDead) return Name;
    return Name+(CanHarvest(Tool) ? TEXT(" carcass   [E] Harvest") : TEXT(" carcass   Equip a hunting knife or axe"));
}

void ASurvivalWildlife::HarvestWith(ASurvivalCharacter& Player,I Tool)
{
    if (!HasAuthority() || !bDead || !CanHarvest(Tool)) return;
    if (!bCut)
    {
        bool bHasRoom=false;
        for (int32 N=0; N<UE_ARRAY_COUNT(Products); ++N)
            if (SurvivalFauna::Yield(Species(),static_cast<SurvivalFauna::Harvest>(N),Tool==I::Knife)>0 &&
                Player.HasRoomForExchange({},Products[N],1)) { bHasRoom=true; break; }
        if (!bHasRoom) { Player.FieldMessage(TEXT("Make room in your pack before harvesting.")); return; }
        bCut=true;
        for (int32 N=0; N<UE_ARRAY_COUNT(Products); ++N)
        {
            const int32 Count=SurvivalFauna::Yield(Species(),static_cast<SurvivalFauna::Harvest>(N),Tool==I::Knife);
            if (Count>0) Remaining.Add({Products[N],Count});
        }
    }
    for (auto& Product : Remaining)
        Product.Count-=Player.CollectHarvest(Product.Item,Product.Count);
    if (!Remaining.ContainsByPredicate([](const auto& Entry){return Entry.Count>0;})) Destroy();
    else Player.FieldMessage(TEXT("Pack full. Remaining materials are still on the carcass."));
}
