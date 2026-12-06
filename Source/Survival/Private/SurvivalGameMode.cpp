#include "SurvivalGameMode.h"
#include "SurvivalThreat.h"
#include "SurvivalBicycle.h"
#include "SurvivalPower.h"
#include "SurvivalStation.h"
#include "Engine/DamageEvents.h"
#include "Components/BoxComponent.h"
#include "GameFramework/PlayerStart.h"

#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "SurvivalBuildChunk.h"
#include "SurvivalCharacter.h"
#include "SurvivalHUD.h"
#include "SurvivalZombie.h"
#include "SurvivalWildlife.h"
#include "SurvivalPlayerController.h"
#include "SurvivalWorldState.h"

namespace
{
const FName GroundTag(TEXT("StructuralGround"));
constexpr double BuildChunkSize = 1600.0;

FIntVector StructureCell(const FVector& Base)
{
    constexpr double CellSize = FSurvivalBuildPlacement::GridSize;
    return FIntVector(FMath::FloorToInt(Base.X / CellSize), FMath::FloorToInt(Base.Y / CellSize),
        FMath::FloorToInt(Base.Z / CellSize));
}
}

ASurvivalGameMode::ASurvivalGameMode()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 0.25f;
    DefaultPawnClass = ASurvivalCharacter::StaticClass();
    HUDClass = ASurvivalHUD::StaticClass();
    GameStateClass = ASurvivalWorldState::StaticClass();
    PlayerControllerClass = ASurvivalPlayerController::StaticClass();
}

void ASurvivalGameMode::BeginPlay()
{
    Super::BeginPlay();
    if (TActorIterator<APlayerStart> Start{GetWorld()}; Start)
    {
        const auto GroundAt=[&](float Forward,float Right,FVector& Point)
        {
            const FVector Near=Start->GetActorLocation()+Start->GetActorForwardVector()*Forward+Start->GetActorRightVector()*Right;
            FHitResult Ground;
            if (!GetWorld()->LineTraceSingleByChannel(Ground,Near+FVector::UpVector*150,Near-FVector::UpVector*800,ECC_Visibility)) return false;
            if (Ground.ImpactNormal.Z<.65 || Cast<ASurvivalBicycle>(Ground.GetActor())) return false;
            Point=Ground.ImpactPoint; return true;
        };
        bool Seen[static_cast<int32>(VehicleDynamics::Kind::Count)]{};
        bool bSolar=false,bGenerator=false;
        for (TActorIterator<ASurvivalBicycle> It(GetWorld()); It; ++It)
        {
            Seen[static_cast<int32>(It->Kind())]=true;
        }
        for (TActorIterator<ASurvivalPower> It(GetWorld()); It; ++It)
        {
            bSolar |= It->Type()==EPowerUnit::Solar;
            bGenerator |= It->Type()==EPowerUnit::Generator;
        }
        FVector Point;
        struct FParking { UClass* Class; float Forward, Right, Height; };
        const FParking Parking[]={
            {ASurvivalBicycle::StaticClass(),220,95,53},{ASurvivalElectricScooter::StaticClass(),220,-95,53},
            {ASurvivalDirtbike::StaticClass(),480,260,57},{ASurvivalPickup::StaticClass(),700,-420,57},
            {ASurvivalScrapHelicopter::StaticClass(),1600,660,57},{ASurvivalQuadrotor::StaticClass(),1050,-900,57}};
        static_assert(UE_ARRAY_COUNT(Parking)==UE_ARRAY_COUNT(Seen));
        for (int32 I=0; I<UE_ARRAY_COUNT(Parking); ++I)
        {
            const auto& Spot=Parking[I];
            if (Seen[I]) continue;
            const auto* Vehicle=Spot.Class->GetDefaultObject<ASurvivalBicycle>();
            const auto* Bounds=CastChecked<UBoxComponent>(Vehicle->GetRootComponent());
            const FCollisionShape Footprint=FCollisionShape::MakeBox(Bounds->GetUnscaledBoxExtent());
            for (const FVector2D Offset : {FVector2D(0,0), FVector2D(450,0), FVector2D(0,450), FVector2D(-450,0), FVector2D(0,-450)})
            {
                if (!GroundAt(Spot.Forward+Offset.X,Spot.Right+Offset.Y,Point)) continue;
                const FVector Center=Point+FVector::UpVector*Spot.Height;
                if (GetWorld()->OverlapBlockingTestByChannel(Center,Start->GetActorQuat(),ECC_Vehicle,Footprint)) continue;
                if (GetWorld()->SpawnActor<ASurvivalBicycle>(Spot.Class,Center,Start->GetActorRotation())) break;
            }
        }
        for (auto Type : {EPowerUnit::Solar,EPowerUnit::Generator})
        {
            if ((Type==EPowerUnit::Solar ? bSolar : bGenerator) || !GroundAt(355,Type==EPowerUnit::Solar ? -125 : 125,Point)) continue;
            if (auto* Unit=GetWorld()->SpawnActor<ASurvivalPower>(Point+FVector::UpVector*100,Start->GetActorRotation()))
            {
                Unit->Initialize(Type);
                Unit->SetActorLocation(Point+FVector::UpVector*(CastChecked<UBoxComponent>(Unit->GetRootComponent())->GetScaledBoxExtent().Z+1));
            }
        }
    }
    if (auto* State = GetGameState<ASurvivalWorldState>())
        State->SetClock(SurvivalClimate::StartMinute, GetDayLengthSeconds());
}

void ASurvivalGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateScavengeCycle();
    WeatherPlayerBase();

    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextEncounterCheck)
    {
        return;
    }
    NextEncounterCheck = Now + 2.0;
    auto* Player = Cast<ASurvivalCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    if (Player && Player->GetHealthPoints() > 0)
    {
        UpdateEncounters(*Player);
        if (Now >= NextWildlifeCheck)
        {
            NextWildlifeCheck = Now + 6.;
            ASurvivalWildlife::Populate(*Player);
        }
    }
    const FString MapName = GetWorld()->GetMapName();
    const bool bCrossroads = MapName.EndsWith(TEXT("L_SouthernCrossroads")) || MapName.EndsWith(TEXT("L_Crossroads"))
        || MapName.EndsWith(TEXT("L_CrossroadsRelief"));
    const bool bNight = SurvivalClimate::SolarAngle(GetWorldMinutes()) > 180.;
    bool bActive = false;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* Controller = It->Get();
        auto* Survivor = Controller ? Cast<ASurvivalCharacter>(Controller->GetPawn()) : nullptr;
        if (!Survivor) continue;
        Survivor->CullDistantHorde();
        if (bCrossroads && Survivor->GetHealthPoints() > 0) Survivor->UpdateHordePressure(Now, bNight);
        bActive |= Survivor->GetLivingNightHorde() > 0;
    }
    if (auto* State = GetGameState<ASurvivalWorldState>()) State->SetHordeEclipse(bActive);
}

void ASurvivalGameMode::TriggerHordeTest(ASurvivalCharacter& Player)
{
#if !UE_BUILD_SHIPPING
    SetTimeOfDay(0.);
    Player.StartNightHorde();
    if (Player.GetLivingNightHorde() > 0)
        if (auto* State = GetGameState<ASurvivalWorldState>()) State->SetHordeEclipse(true);
#endif
}

void ASurvivalGameMode::UpdateEncounters(ASurvivalCharacter& Player)
{
    const FVector Center = Player.GetActorLocation();
    const bool bInMetro = Player.ActorHasTag(TEXT("CrossroadsMetroPassenger"));
    for (auto It = AmbientEnemies.CreateIterator(); It; ++It)
    {
        ASurvivalZombie* Enemy = It.Value().Get();
        if (!Enemy)
        {
            ClearedEncounters.Add(It.Key());
            It.RemoveCurrent();
        }
        else if (Enemy->ActorHasTag(TEXT("MetroEncounter")) != bInMetro ||
            FVector::DistSquared(Center, Enemy->GetActorLocation()) > FMath::Square(13500.0))
        {
            Enemy->Destroy();
            It.RemoveCurrent();
        }
    }

    const int32 Stage = Player.GetEncounterStage();
    const int32 MaxAlive = 3 + Stage;
    const int32 Slots=FMath::Min(8,2+Stage);
    for (TActorIterator<ATargetPoint> Marker(GetWorld()); Marker && AmbientEnemies.Num() < MaxAlive; ++Marker)
    {
        if (!Marker->ActorHasTag(TEXT("EnemyEncounter")) || Marker->ActorHasTag(TEXT("MetroEncounter")) != bInMetro)
        {
            continue;
        }
        const FVector Origin = Marker->GetActorLocation();
        const double Distance = FVector::DistSquared(Center, Origin);
        if (Distance > FMath::Square(7500.0) || Distance < FMath::Square(1000.0))
        {
            continue;
        }

        int32 Remaining=8+Player.ThreatPoints()/2;
        FRandomStream Stream(GetTypeHash(Marker->GetFName()) ^ LootSeed);
        const int Preferred=Marker->ActorHasTag(TEXT("ToxicHabitat")) ? 3 : Marker->ActorHasTag(TEXT("HoundHabitat")) ? 2 : 1;
        for (int32 Slot = 0; Remaining>=4 && Slot < Slots && AmbientEnemies.Num() < MaxAlive; ++Slot)
        {
            const FName Id(*FString::Printf(TEXT("%s_%d"), *Marker->Tags[0].ToString(), Slot));
            const auto Member=SurvivalThreat::Choose(Remaining,Preferred,[&Stream]{return Stream.FRand();});
            const auto* Existing=AmbientEnemies.Find(Id);
            Remaining-=Existing && Existing->IsValid() ? Existing->Get()->ThreatCost() : Member.cost();
            if (Existing || ClearedEncounters.Contains(Id)) continue;
            const auto Kind=static_cast<EEncounterEnemy>(Member.kind);

            const FVector Offset = Slot == 0 ? FVector::ZeroVector :
                FVector::ForwardVector.RotateAngleAxis(FMath::FRandRange(0.f, 360.f), FVector::UpVector) * 180.0;
            if (ASurvivalZombie* Enemy = ASurvivalZombie::SpawnOnGround(*GetWorld(), Origin + Offset, Kind, Stage, false,Member.armor))
            {
                if (bInMetro) Enemy->Tags.AddUnique(TEXT("MetroEncounter"));
                AmbientEnemies.Add(Id, Enemy);
            }
        }
    }
}

void ASurvivalGameMode::RegisterScavengeObject(ASurvivalSupplyCrate& Object)
{
    if (LootSeed == 0)
    {
        LootSeed = FMath::RandRange(1, MAX_int32 - 1);
    }
    ScavengeObjects.Add(TWeakObjectPtr<ASurvivalSupplyCrate>(&Object));
    RefreshScavengeObject(Object);
}

void ASurvivalGameMode::UnregisterScavengeObject(ASurvivalSupplyCrate& Object)
{
    ScavengeObjects.Remove(TWeakObjectPtr<ASurvivalSupplyCrate>(&Object));
}

void ASurvivalGameMode::RememberScavengeObject(FName Id, const FSurvivalScavengeState& State)
{
    ScavengeState.Add(Id, State);
}

void ASurvivalGameMode::RefreshScavengeObject(ASurvivalSupplyCrate& Object) const
{
    const FName Id = Object.GetLootId();
    const uint32 Seed = HashCombineFast(GetTypeHash(Id), HashCombineFast(LootSeed, LootCycle));
    Object.SetLootCycle(static_cast<int32>(Seed), ScavengeState.Find(Id));
}

void ASurvivalGameMode::WeatherPlayerBase()
{
    const double Now = GetWorld()->GetTimeSeconds();
    const double Interval = GetDayLengthSeconds();
    if (NextWeathering == 0.) NextWeathering = Now + Interval;
    if (Now < NextWeathering) return;
    NextWeathering = Now + Interval;

    TArray<FVector> Claims;
    for (TActorIterator<ASurvivalStation> It(GetWorld()); It; ++It)
        if (It->Kind() == ESurvivalItem::ClaimBlock) Claims.Add(It->GetActorLocation());
    const auto Protected = [&Claims](const FVector& Point)
    {
        return Claims.ContainsByPredicate([&Point](const FVector& Center){
            return FVector::DistSquared(Point, Center) <= FMath::Square(3200.);
        });
    };
    // Collapse can remove multiple entries from the support graph in one call.
    TSet<int32> ProtectedPieces;
    for (int32 Id : PlayerBuiltIds)
        if (const auto* Piece = RegisteredPieces.Find(Id); Piece && Protected(Piece->Placement.Base))
            ProtectedPieces.Add(Id);
    Structure.IncludeLoadBearingSupports(ProtectedPieces);
    const auto Candidates = PlayerBuiltIds.Array();
    for (int32 Id : Candidates)
    {
        const auto* Piece = RegisteredPieces.Find(Id);
        if (!Piece || !Piece->Chunk.IsValid()) { PlayerBuiltIds.Remove(Id); continue; }
        if (!ProtectedPieces.Contains(Id)) Piece->Chunk->ApplyWeathering(Id);
    }
    for (TActorIterator<ASurvivalSupplyCrate> It(GetWorld()); It; ++It)
        if (It->IsPlayerStorage() && !Protected(It->GetActorLocation()))
            It->TakeDamage(6.f, FDamageEvent(), nullptr, nullptr);
}

void ASurvivalGameMode::UpdateScavengeCycle()
{
    // This clock advances with world play time and is independent of developer time-of-day changes.
    const double Period = static_cast<double>(FMath::Max(1, LootRefreshDays))
        * GetDayLengthSeconds();
    const int32 CurrentCycle = FMath::FloorToInt32(GetWorld()->GetTimeSeconds() / Period);
    if (CurrentCycle == LootCycle)
    {
        return;
    }

    LootCycle = CurrentCycle;
    ScavengeState.Reset();
    for (auto It = ScavengeObjects.CreateIterator(); It; ++It)
    {
        if (ASurvivalSupplyCrate* Object = It->Get())
        {
            RefreshScavengeObject(*Object);
        }
        else
        {
            It.RemoveCurrent();
        }
    }
}

int32 ASurvivalGameMode::GetWorldMinutes() const
{
    const auto* State = GetGameState<ASurvivalWorldState>();
    return FMath::FloorToInt32(State ? State->GetCalendarMinute() : SurvivalClimate::StartMinute);
}

bool ASurvivalGameMode::SetTimeOfDay(double Hour)
{
    auto* State = GetGameState<ASurvivalWorldState>();
    if (!State || !FMath::IsFinite(Hour) || Hour < 0. || Hour >= 24.) return false;
    constexpr int32 MinutesPerDay = SurvivalClimate::MinutesPerDay;
    const int32 Day = GetWorldMinutes() / MinutesPerDay;
    const int32 Minute = FMath::Min(MinutesPerDay - 1, FMath::RoundToInt32(Hour * 60.));
    State->SetClock(Day * MinutesPerDay + Minute, GetDayLengthSeconds());
    return true;
}

bool ASurvivalGameMode::SetSurvivalDay(int32 Day)
{
    auto* State = GetGameState<ASurvivalWorldState>();
    if (!State || Day < 1 || Day > 100000) return false;
    constexpr int32 MinutesPerDay = SurvivalClimate::MinutesPerDay;
    State->SetClock((Day - 1) * MinutesPerDay + GetWorldMinutes() % MinutesPerDay, GetDayLengthSeconds());
    return true;
}

ASurvivalBuildChunk* ASurvivalGameMode::FindOrCreateChunk(const FVector& Base)
{
    const FIntPoint Key(FMath::FloorToInt(Base.X / BuildChunkSize), FMath::FloorToInt(Base.Y / BuildChunkSize));
    ASurvivalBuildChunk* Chunk = BuildChunks.FindRef(Key).Get();
    if (!IsValid(Chunk))
    {
        const FVector Origin(Key.X * BuildChunkSize, Key.Y * BuildChunkSize, 0.0);
        FActorSpawnParameters Params;
        Params.OverrideLevel = GetWorld()->PersistentLevel;
        Chunk = GetWorld()->SpawnActor<ASurvivalBuildChunk>(Origin, FRotator::ZeroRotator, Params);
        if (Chunk)
        {
            BuildChunks.Add(Key, Chunk);
        }
    }
    return Chunk;
}

bool ASurvivalGameMode::AddPlan(const FSurvivalBuildPlacement& Placement)
{
    ASurvivalBuildChunk* Chunk = FindOrCreateChunk(Placement.Base);
    if (!Chunk || !Chunk->AddPlan(Placement))
    {
        return false;
    }

    PlannedCost.Add(Placement.GetPiece().Cost);
    return true;
}

void ASurvivalGameMode::RemovePlan(const FSurvivalPlanTarget& Target)
{
    if (const FSurvivalBuildPlacement* Plan = Target.GetPlan())
    {
        PlannedCost.Spend(Plan->GetPiece().Cost);
        Target.Chunk->RemovePlan(Target.PlanIndex);
    }
}

bool ASurvivalGameMode::HasGroundFooting(const FSurvivalBuildPlacement& Placement) const
{
    const FVector Probe(0, 0, 8);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(StructuralGround), false);
    for (const FBox& Box : Placement.GetPiece().Boxes)
    {
        if (Box.Min.Z != 0.0)
        {
            continue;
        }
        for (double X : {Box.Min.X + 2.0, Box.Max.X - 2.0})
        {
            for (double Y : {Box.Min.Y + 2.0, Box.Max.Y - 2.0})
            {
                const FVector Foot = Placement.MeshOrigin() + Placement.Rotation.RotateVector(FVector(X, Y, 0));
                FHitResult Hit;
                if (!GetWorld()->LineTraceSingleByChannel(Hit, Foot + Probe, Foot - Probe, ECC_Visibility, Query)
                    || Hit.ImpactNormal.Z < 0.95 || !Hit.GetActor() || !Hit.GetActor()->ActorHasTag(GroundTag))
                {
                    return false;
                }
            }
        }
    }
    return true;
}

void ASurvivalGameMode::FindContacts(const FSurvivalBuildPlacement& Placement,
    TArray<FSurvivalSupportLink>& Supports, TArray<FSurvivalSupportLink>& Dependents) const
{
    const FIntVector Cell = StructureCell(Placement.Base);
    // Current pieces are one cell wide and at most two cells tall.
    for (int32 X = -1; X <= 1; ++X)
    {
        for (int32 Y = -1; Y <= 1; ++Y)
        {
            for (int32 Z = -3; Z <= 3; ++Z)
            {
                const TArray<int32>* Candidates = PiecesByCell.Find(Cell + FIntVector(X, Y, Z));
                if (!Candidates)
                {
                    continue;
                }
                for (int32 Id : *Candidates)
                {
                    const FSurvivalBuildPlacement& Other = RegisteredPieces.FindChecked(Id).Placement;
                    const int32 Support = Placement.SupportCostFrom(Other);
                    const int32 Dependent = Other.SupportCostFrom(Placement);
                    if (Support >= 0)
                    {
                        Supports.Add({Id, Support});
                    }
                    if (Dependent >= 0)
                    {
                        Dependents.Add({Id, Dependent});
                    }
                }
            }
        }
    }
}

bool ASurvivalGameMode::HasSupportedContact(const TArray<FSurvivalSupportLink>& Supports) const
{
    return Supports.ContainsByPredicate([this](const FSurvivalSupportLink& Link)
    {
        return Structure.GetBudget(Link.Id) >= Link.Cost;
    });
}

bool ASurvivalGameMode::HasReservedCellConflict(const FSurvivalBuildPlacement& Placement, bool bIncludePlans) const
{
    const int32 X = FMath::FloorToInt32(Placement.Base.X / BuildChunkSize);
    const int32 Y = FMath::FloorToInt32(Placement.Base.Y / BuildChunkSize);
    for (int32 DX = -1; DX <= 1; ++DX)
    {
        for (int32 DY = -1; DY <= 1; ++DY)
        {
            const ASurvivalBuildChunk* Chunk = BuildChunks.FindRef(FIntPoint(X + DX, Y + DY)).Get();
            if (Chunk && Chunk->HasReservedCellConflict(Placement, bIncludePlans))
            {
                return true;
            }
        }
    }
    return false;
}

bool ASurvivalGameMode::CanSupport(const FSurvivalBuildPlacement& Placement) const
{
    if (HasGroundFooting(Placement))
    {
        return true;
    }
    TArray<FSurvivalSupportLink> Supports, Dependents;
    FindContacts(Placement, Supports, Dependents);
    return HasSupportedContact(Supports);
}

void ASurvivalGameMode::RegisterPiece(int32 Id, ASurvivalBuildChunk& Chunk,
    const FSurvivalBuildPlacement& Placement, bool bGrounded, const TArray<FSurvivalSupportLink>& Supports,
    const TArray<FSurvivalSupportLink>& Dependents)
{
    RegisteredPieces.Add(Id, FRegisteredPiece{&Chunk, Placement});
    PiecesByCell.FindOrAdd(StructureCell(Placement.Base)).Add(Id);
    Structure.Add(Id, Placement.GetPiece().SupportCapacity(), bGrounded, Supports, Dependents);
}

bool ASurvivalGameMode::FinishPlan(const FSurvivalPlanTarget& Target, FSurvivalMaterials& Inventory)
{
    const FSurvivalBuildPlacement* Plan = Target.GetPlan();
    if (!Plan)
    {
        return false;
    }
    const FSurvivalBuildPlacement Placement = *Plan;
    const FSurvivalMaterials Cost = Placement.GetPiece().Cost;
    if (!Cost.MissingFrom(Inventory).IsEmpty())
    {
        return false;
    }
    const bool bGrounded = HasGroundFooting(Placement);
    TArray<FSurvivalSupportLink> Supports, Dependents;
    FindContacts(Placement, Supports, Dependents);
    const int32 Id = NextStructureId;
    if ((!bGrounded && !HasSupportedContact(Supports)) || !Target.Chunk->FinishPlan(Target.PlanIndex, Id))
    {
        return false;
    }

    ++NextStructureId;
    RegisterPiece(Id, *Target.Chunk, Placement, bGrounded, Supports, Dependents);
    PlayerBuiltIds.Add(Id);
    Inventory.Spend(Cost);
    PlannedCost.Spend(Cost);
    return true;
}

bool ASurvivalGameMode::BeginAuthoredPrefab(FName PrefabId)
{
    if (PrefabId.IsNone())
    {
        return true;
    }
    if (InitializedPrefabs.Contains(PrefabId))
    {
        return false;
    }
    // Runtime build chunks retain the current pieces and any repairs after the level cell unloads.
    InitializedPrefabs.Add(PrefabId);
    return true;
}

bool ASurvivalGameMode::AddAuthoredPiece(const FSurvivalBuildPlacement& Placement)
{
    const bool bGrounded = HasGroundFooting(Placement);
    TArray<FSurvivalSupportLink> Supports, Dependents;
    FindContacts(Placement, Supports, Dependents);
    if (!bGrounded && !HasSupportedContact(Supports))
    {
        return false;
    }
    const int32 Id = NextStructureId;
    ASurvivalBuildChunk* Chunk = FindOrCreateChunk(Placement.Base);
    if (!Chunk || !Chunk->AddFinishedPiece(Placement, Id))
    {
        return false;
    }

    ++NextStructureId;
    RegisterPiece(Id, *Chunk, Placement, bGrounded, Supports, Dependents);
    return true;
}

void ASurvivalGameMode::RemoveStructure(int32 Id)
{
    if (!RegisteredPieces.Contains(Id))
    {
        return;
    }
    TArray<int32> Removed = Structure.Remove(Id);
    Removed.Add(Id);
    TMap<ASurvivalBuildChunk*, TSet<int32>> Batches;
    for (int32 PieceId : Removed)
    {
        FRegisteredPiece Piece;
        if (!RegisteredPieces.RemoveAndCopyValue(PieceId, Piece))
        {
            continue;
        }
        const FIntVector Cell = StructureCell(Piece.Placement.Base);
        TArray<int32>& Entries = PiecesByCell.FindChecked(Cell);
        Entries.RemoveSwap(PieceId);
        if (Entries.IsEmpty())
        {
            PiecesByCell.Remove(Cell);
        }
        if (ASurvivalBuildChunk* Chunk = Piece.Chunk.Get())
        {
            Batches.FindOrAdd(Chunk).Add(PieceId);
        }
    }

    int32 DebrisSlots = 12;
    for (const TPair<ASurvivalBuildChunk*, TSet<int32>>& Batch : Batches)
    {
        Batch.Key->RemoveFinishedPieces(Batch.Value, DebrisSlots);
    }
}
