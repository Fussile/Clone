#include "SurvivalCharacter.h"
#include "SurvivalAcoustics.h"
#include "SurvivalMetroAccess.h"

#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "SurvivalBuildChunk.h"
#include "SurvivalGear.h"
#include "SurvivalPower.h"
#include "SurvivalStation.h"
#include "SurvivalZombie.h"
#include "SurvivalWildlife.h"
#include "SurvivalResident.h"
#include "Kismet/GameplayStatics.h"
#include "SurvivalWorldDoor.h"
#include "SurvivalFieldTools.h"
#include "SurvivalWorldState.h"

namespace
{
using I = ESurvivalItem;
constexpr double FieldReach = 260.;

// Re-trace to the reported contact on authority. The extended end reaches the far side of network rounding.
bool ConfirmFieldContact(const ASurvivalCharacter& Player, const FVector& Point, FHitResult& Hit)
{
    FVector Eye;
    FRotator Rotation;
    Player.GetActorEyesViewPoint(Eye, Rotation);
    const FVector Ray = Point - Eye;
    if (Point.ContainsNaN() || Ray.SizeSquared() > FMath::Square(FieldReach + 6.)) return false;
    return Player.GetWorld()->LineTraceSingleByChannel(Hit, Eye, Point + Ray.GetSafeNormal() * 4., ECC_Visibility,
        FCollisionQueryParams(SCENE_QUERY_STAT(WorkshopContact), false, &Player)) &&
        FVector::DistSquared(Hit.ImpactPoint, Point) < 64.;
}

bool CanReachStation(const ASurvivalCharacter& Player, ASurvivalStation* Station, const FVector& Point)
{
    if (!IsValid(Station) || Point.ContainsNaN() || !Station->GetComponentsBoundingBox().ExpandBy(3.).IsInsideOrOn(Point)) return false;
    FVector Eye;
    FRotator Rotation;
    Player.GetActorEyesViewPoint(Eye, Rotation);
    if (FVector::DistSquared(Eye, Point) > FMath::Square(FieldReach + 6.)) return false;
    FHitResult Hit;
    return !Player.GetWorld()->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility,
        FCollisionQueryParams(SCENE_QUERY_STAT(WorkshopAccess), false, &Player)) || Hit.GetActor() == Station;
}

bool IsTree(const FHitResult& Hit)
{
    return Hit.Item != INDEX_NONE && IsValid(Hit.GetActor()) && Hit.GetActor()->Tags.ContainsByPredicate([](FName Tag)
    {
        const FString Name = Tag.ToString();
        return Name.StartsWith(TEXT("CrossroadsVegetation_")) && Name.EndsWith(TEXT("_Trunks"));
    });
}

int32 FiberGear(I Item)
{
    if (Item != I::FiberShirt && Item != I::FiberPants) return INDEX_NONE;
    const TCHAR* Id = Item == I::FiberShirt ? TEXT("woven_fiber_shirt") : TEXT("woven_fiber_trousers");
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(SurvivalGear); ++Index)
        if (FCString::Strcmp(Id,SurvivalGear[Index].Id) == 0) return Index;
    return INDEX_NONE;
}
}

void ASurvivalCharacter::FieldMessage(const FString& Text) const
{
    if (auto* Player = Cast<APlayerController>(GetController())) Player->ClientMessage(Text);
}

bool ASurvivalCharacter::FindFieldHit(FHitResult& Hit) const
{
    return FindWorldAimHit(FieldReach, Hit) && HasReachTo(Hit.ImpactPoint, FieldReach);
}

FString ASurvivalCharacter::FieldPrompt() const
{
    if (bBuildMode || bInventoryOpen || HealthPoints <= 0) return {};
    FHitResult Hit;
    if (FindFieldHit(Hit) && IsValid(Hit.GetActor()))
    {
        if (const auto* Access = Cast<ASurvivalMetroAccess>(Hit.GetActor()))
            return GetNetMode() == NM_Standalone ? FString(TEXT("[E] ")) + Access->AccessLabel : FString{};
        if (const auto* Animal = Cast<ASurvivalWildlife>(Hit.GetActor()))
            return Animal->Prompt(GetHotbarItem(ActiveHotbarSlot));
        if (const auto* Resident = Cast<ASurvivalResident>(Hit.GetActor())) return Resident->IsRaider() ? Resident->Description() : TEXT("[E] Talk   ") + Resident->Description();
        if (const auto* Station = Cast<ASurvivalStation>(Hit.GetActor()))
        {
            const I Kind = Station->Kind();
            if (Kind == I::ClaimBlock) return TEXT("Claim active within 32 metres");
            if (Kind == I::Table) return TEXT("Timber table");
            const bool Rest = Kind == I::Bed || Kind == I::Bedroll || Kind == I::Chair;
            return FString::Printf(TEXT("[E] %s%s"), Rest ? TEXT("Rest at ") : TEXT("Use "), SurvivalItemName(Kind));
        }
        if (IsTree(Hit)) return TEXT("[E] Gather wood and fibers");
        if (GetHotbarItem(ActiveHotbarSlot) == I::Hammer)
            if (auto* Chunk = Cast<ASurvivalBuildChunk>(Hit.GetActor()))
                if (const auto* Piece = Chunk->FindFinished(Hit)) return Piece->UpgradePrompt();
        if (Cast<ASurvivalWorldDoor>(Hit.GetActor()) || Cast<ASurvivalSupplyCrate>(Hit.GetActor()) ||
            Cast<ASurvivalBuildChunk>(Hit.GetActor()) || Hit.GetActor()->ActorHasTag(TEXT("CrossroadsRoofLadder"))) return {};
    }
    if (bTouchingWater && !bHeadUnderwater && Vitals.Thirst < FSurvivalVitals::Max) return TEXT("[E] Drink untreated water (high illness risk)");
    return {};
}

bool ASurvivalCharacter::FieldInteract()
{
    if (bBuildMode) return false;
    FHitResult Hit;
    if (FindFieldHit(Hit) && IsValid(Hit.GetActor()))
    {
        if (auto* Access = Cast<ASurvivalMetroAccess>(Hit.GetActor()))
        {
            if (!Access->Use(*this)) FieldMessage(TEXT("Metro access unavailable."));
            return true;
        }
        if (auto* Resident = Cast<ASurvivalResident>(Hit.GetActor()); Resident && !Resident->IsRaider())
        {
            FieldMessage(Resident->Greeting());
            return true;
        }
        if (auto* Station = Cast<ASurvivalStation>(Hit.GetActor()))
        {
            const I Kind = Station->Kind();
            if (Kind == I::Table || Kind == I::ClaimBlock) return true;
            if (Kind == I::Bedroll || Kind == I::Bed || Kind == I::Chair)
            {
                if (GetWorld()->GetTimeSeconds() >= NextRest)
                {
                    NextRest = GetWorld()->GetTimeSeconds() + 3.;
                    Vitals.Stamina = FMath::Min(FSurvivalVitals::Max, Vitals.Stamina + (Kind == I::Bed ? 30.f : Kind == I::Chair ? 8.f : 15.f));
                    FieldMessage(FString::Printf(TEXT("Rested at the %s."), SurvivalItemName(Kind)));
                }
                return true;
            }
            Acoustics->Action(ESurvivalSound::Switch);
            OpenStation = Station;
            StationContact = Hit.ImpactPoint;
            SetInventoryOpen(true);
            return true;
        }
        if (IsTree(Hit))
        {
            const bool bAxe = GetHotbarItem(ActiveHotbarSlot) == I::StoneAxe;
            ServerPrimitiveHit(Hit.GetActor(), FVector_NetQuantize10(Hit.ImpactPoint), static_cast<uint8>(bAxe ? I::StoneAxe : I::None));
            return true;
        }
        if (Cast<ASurvivalBuildChunk>(Hit.GetActor()) || Cast<ASurvivalSupplyCrate>(Hit.GetActor()) ||
            Cast<ASurvivalWorldDoor>(Hit.GetActor()) || Hit.GetActor()->ActorHasTag(TEXT("CrossroadsRoofLadder"))) return false;
    }
    if (!bTouchingWater || bHeadUnderwater || Vitals.Thirst >= FSurvivalVitals::Max || FindPlan().GetPlan()) return false;
    if (GetWorld()->GetTimeSeconds() >= NextFieldAction)
    {
        NextFieldAction = GetWorld()->GetTimeSeconds() + 1.;
        DrinkFieldWater(I::RawWater);
    }
    return true;
}

int32 ASurvivalCharacter::CollectHarvest(ESurvivalItem Resource, int32 Offered)
{
    int32 Count = Offered;
    while (Count > 0 && !HasRoomForExchange({},Resource,Count)) --Count;
    if (Count > 0)
    {
        ChangeItemCount(Resource,Count);
        SyncPack();
        FieldMessage(FString::Printf(TEXT("+%d %s"),Count,SurvivalItemName(Resource)));
    }
    return Count;
}

void ASurvivalCharacter::DrinkFieldWater(I Quality)
{
    Acoustics->Action(ESurvivalSound::Drink);
    const bool bClean = Quality == I::Water;
    Vitals.Thirst = FMath::Min(FSurvivalVitals::Max, Vitals.Thirst + (bClean ? 42.f : 20.f));
    if (!bClean && FMath::FRand() < SurvivalWaterIllnessChance(Quality))
    {
        WaterIllness = 60.f;
        FieldMessage(TEXT("Waterborne illness: losing hydration and food for one minute."));
    }
}

bool ASurvivalCharacter::StationInReach() const
{
    if (!OpenStation.IsValid() || !bInventoryOpen || HealthPoints <= 0) return false;
    return CanReachStation(*this, OpenStation.Get(), StationContact);
}

ESurvivalItem ASurvivalCharacter::StationSlot(int32 Index) const
{
    if (!OpenStation.IsValid()) return I::None;
    const auto Options = ASurvivalStation::Slots(OpenStation->Kind());
    return Options.IsValidIndex(Index) ? Options[Index] : I::None;
}

FString ASurvivalCharacter::StationStatus() const
{
    if (!OpenStation.IsValid()) return {};
    FString Status = SurvivalItemName(OpenStation->Kind());
    if (!StationInReach()) return Status + TEXT(" (out of reach)");
    for (auto Slot : ASurvivalStation::Slots(OpenStation->Kind()))
        if (OpenStation->Installed(Slot)) Status += FString::Printf(TEXT("  /  %s"), SurvivalItemName(Slot));
    return Status;
}

bool ASurvivalCharacter::CanToggleModule(int32 Index) const
{
    const auto Module = StationSlot(Index);
    if (bFieldRequestPending || Module == I::None || !StationInReach()) return false;
    return OpenStation->Installed(Module) ? HasRoomForExchange({}, Module, 1) : GetItemCount(Module) > 0;
}

void ASurvivalCharacter::ToggleModule(int32 Index)
{
    if (!CanToggleModule(Index)) return;
    const auto Module = StationSlot(Index);
    const bool bInstall = !OpenStation->Installed(Module);
    bFieldRequestPending = true;
    if (bInstall)
    {
        PendingFieldItem = Module;
        ChangeItemCount(Module, -1);
        SyncPack();
    }
    ServerChangeModule(OpenStation.Get(), static_cast<uint8>(Module), bInstall, FVector_NetQuantize10(StationContact));
}

void ASurvivalCharacter::ServerChangeModule_Implementation(ASurvivalStation* Station, uint8 ModuleId, bool bInstall, FVector_NetQuantize10 Point)
{
    const bool bOK = HealthPoints > 0 && CanReachStation(*this, Station, Point) &&
        Station->SetInstalled(static_cast<I>(ModuleId), bInstall);
    if (bOK) USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Metal, Point);
    ClientFieldResult(bOK, bOK && !bInstall ? ModuleId : static_cast<uint8>(I::None));
}

int32 ASurvivalCharacter::IngredientCost(const FSurvivalRecipe& Recipe, const FSurvivalIngredient& Ingredient, int32 Quantity) const
{
    const int32 Cost = Ingredient.Count * Quantity;
    if (OpenStation.IsValid() && OpenStation->Kind() == Recipe.Station)
    {
        if ((Recipe.Station == I::Forge && Ingredient.Item == I::Timber && OpenStation->Installed(I::Bellows)) ||
            ((Recipe.Station == I::Stove || Recipe.Station == I::Printer) && Ingredient.Item == I::FuelCell && OpenStation->Installed(I::PowerSupply)))
            return (Cost + 1) / 2;
    }
    return Cost;
}

void ASurvivalCharacter::PlaceKit(I Item)
{
    FHitResult Hit;
    if (!FindFieldHit(Hit) || Hit.ImpactNormal.Z < .85f || FVector::Dist2D(GetActorLocation(), Hit.ImpactPoint) < 80.)
    {
        FieldMessage(TEXT("Aim at level ground a step away."));
        return;
    }
    bFieldRequestPending = true;
    PendingFieldItem = Item;
    auto& Belt = Toolbelt[ActiveHotbarSlot];
    if (Belt.Item == Item && --Belt.Count == 0) Belt = {};
    ChangeItemCount(Item, -1);
    SyncPack();
    ServerPlaceKit(static_cast<uint8>(Item), FVector_NetQuantize10(Hit.ImpactPoint));
}

void ASurvivalCharacter::ServerPlaceKit_Implementation(uint8 ItemId, FVector_NetQuantize10 Point)
{
    const auto Item = static_cast<I>(ItemId);
    FHitResult Hit;
    AActor* Placed = nullptr;
    if (HealthPoints > 0 && Item!=I::SolarKit && Item!=I::GeneratorKit && ASurvivalStation::IsKit(Item) && ConfirmFieldContact(*this, Point, Hit) && Hit.ImpactNormal.Z >= .85f
        && !Cast<APawn>(Hit.GetActor()) && !Cast<ASurvivalWildlife>(Hit.GetActor()))
    {
        const FRotator Facing(0, GetActorRotation().Yaw, 0);
        const FVector Box = ASurvivalStation::Extent(Item);
        const FVector Base = Hit.ImpactPoint + FVector(0,0,2);
        const bool bPower = Item == I::WorkLamp || Item == I::BaseBattery;
        if (bPower || !GetWorld()->OverlapBlockingTestByChannel(Base + FVector(0,0,Box.Z), Facing.Quaternion(), ECC_Pawn,
            FCollisionShape::MakeBox(Box)))
        {
            FActorSpawnParameters Params;
            Params.OverrideLevel = GetWorld()->PersistentLevel;
            if (Item >= I::SmallBox && Item <= I::Locker)
            {
                const FTransform Shape(Facing, Base + FVector(0,0,Box.Z), Box / 50.);
                Params.bDeferConstruction = true;
                auto* Storage = Cast<ASurvivalSupplyCrate>(GetWorld()->SpawnActor(ASurvivalSupplyCrate::StaticClass(), &Shape, Params));
                if (Storage)
                {
                    Storage->InitializeStorage(Item);
                    Storage->FinishSpawning(Shape);
                }
                Placed = Storage;
            }
            else if (bPower)
            {
                const auto Type = Item == I::BaseBattery ? EPowerUnit::Battery : EPowerUnit::Lamp;
                Placed = ASurvivalPower::Place(*GetWorld(),Hit.ImpactPoint,Facing,Type,
                    Type == EPowerUnit::Battery ? 100 : 0,25.f,GetPlayerState());
            }
            else if (auto* Station = GetWorld()->SpawnActor<ASurvivalStation>(Base, Facing, Params))
            {
                Station->Initialize(Item);
                Placed = Station;
            }
        }
    }
    if (Placed) USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Build, Placed->GetActorLocation());
    ClientFieldResult(Placed != nullptr, static_cast<uint8>(I::None));
}

void ASurvivalCharacter::ClientFieldResult_Implementation(bool bSuccess, uint8 ReturnId)
{
    if (!bFieldRequestPending) return;
    const auto Returned = bSuccess ? static_cast<I>(ReturnId) : PendingFieldItem;
    if (Returned == I::GeneratorKit && !bSuccess)
    {
        FSurvivalLootSlot Kit;
        Kit.ItemId=static_cast<uint8>(Returned);
        Kit.Count=1;
        Kit.Generator=PendingGenerator;
        StoreInventoryLoot(MakeArrayView(&Kit,1), INDEX_NONE, false);
    }
    else if (Returned != I::None) ChangeItemCount(Returned, bSuccess ? 1 : PendingMaterialCount);
    PendingGenerator={};
    PendingMaterialCount = 1;
    if (!bSuccess) FieldMessage(TEXT("Action could not be completed."));
    bFieldRequestPending = false;
    PendingFieldItem = I::None;
    SyncPack();
}

void ASurvivalCharacter::ServerWearFiber_Implementation(uint8 ItemId)
{
    const int32 Gear = FiberGear(static_cast<I>(ItemId));
    const bool bOK = Gear != INDEX_NONE && HealthPoints > 0;
    if (bOK)
    {
        OwnedGear.Emplace(Gear,1,0);
        ServerSetGearEquipped_Implementation(Gear, true,1,0);
        ForceNetUpdate();
    }
    ClientFieldResult(bOK, static_cast<uint8>(I::None));
}

void ASurvivalCharacter::UsePrimitiveTool(I Tool)
{
    FHitResult Hit;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < FieldReadyAt) return;
    if (Tool == I::Chainsaw)
    {
        if (SawPulses == 0)
        {
            if (GetItemCount(I::FuelCell) < 1)
            {
                bSawHeld = false;
                FieldMessage(TEXT("Electric chainsaw needs a power cell."));
                return;
            }
            ChangeItemCount(I::FuelCell, -1);
            SawPulses = 100;
        }
        --SawPulses;
    }
    else Acoustics->Action(ESurvivalSound::BowLoose);
    ToolSwingStart = Now;
    FieldReadyAt = Now + (IsModernTool(Tool) ? FieldTool(Tool).Interval : .85) * FearRecoveryScale();
    if (FindWeaponHit(FieldReach, Hit) && HasReachTo(Hit.ImpactPoint, FieldReach))
        ServerPrimitiveHit(Hit.GetActor(), FVector_NetQuantize10(Hit.ImpactPoint), static_cast<uint8>(Tool));
    else if (IsModernTool(Tool))
        ServerPrimitiveHit(nullptr, FVector_NetQuantize10(FVector::ZeroVector), static_cast<uint8>(Tool));
}

void ASurvivalCharacter::ServerPrimitiveHit_Implementation(AActor* Target, FVector_NetQuantize10 Point, uint8 ToolId)
{
    const auto Tool = static_cast<I>(ToolId);
    FHitResult Hit;
    const double Now = GetWorld()->GetTimeSeconds();
    if (HealthPoints <= 0 || Now < NextServerFieldAction) return;
    if (Tool==I::StoneAxe && VisibleFieldTool!=ToolId) return;
    if (IsModernTool(Tool))
    {
        if (VisibleFieldTool != ToolId) return;
        NextServerFieldAction = Now + FieldTool(Tool).Interval * FearRecoveryScale();
        MulticastToolSwing(ToolId);
    }
    if (!IsValid(Target) ||
        (!IsModernTool(Tool) && Tool != I::None && Tool != I::StoneAxe && Tool != I::StoneSpear) ||
        !ConfirmFieldContact(*this, Point, Hit) || Hit.GetActor() != Target) return;
    const bool Modern = IsModernTool(Tool);
    const float Damage = Modern ? FieldTool(Tool).Damage : Tool == I::StoneSpear ? 24.f : 18.f;
    const double Interval = (Modern ? FieldTool(Tool).Interval : .85) * FearRecoveryScale();
    const int32 Wood = Modern ? FieldTool(Tool).Timber : Tool == I::StoneAxe ? 4 : Tool == I::None ? 1 : 0;
    if (auto* Prop = Cast<ASurvivalSupplyCrate>(Target); Prop && !Prop->IsSearchable())
    {
        NextServerFieldAction = Now + Interval;
        UGameplayStatics::ApplyDamage(Prop, Damage, GetController(), this, nullptr);
    }
    else if (Tool == I::Pick && Hit.Item != INDEX_NONE && Target->Tags.ContainsByPredicate([](FName Tag)
        {
            const FString Name = Tag.ToString();
            return Name.StartsWith(TEXT("CrossroadsVegetation_")) &&
                (Name.EndsWith(TEXT("_Boulder")) || Name.EndsWith(TEXT("_Stones")));
        }))
    {
        NextServerFieldAction = Now + Interval;
        ClientGather(0, 0, 3);
        USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Metal, Point);
    }
    else if (Tool == I::Shovel && !Cast<APawn>(Target) && Hit.ImpactNormal.Z > .65 &&
        GetWorld()->GetGameState<ASurvivalWorldState>() &&
        GetWorld()->GetGameState<ASurvivalWorldState>()->ClearSnowAt(Hit.ImpactPoint, this))
    {
        NextServerFieldAction = Now + Interval;
        USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Chop, Point);
    }
    else if (IsTree(Hit) && Wood > 0)
    {
        NextServerFieldAction = Now + (Modern ? Interval : Tool == I::StoneAxe ? 1.5 : 3.);
        USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Chop, Point);
        ClientGather(Wood, 1, 0);
    }
    else if (auto* Animal = Cast<ASurvivalWildlife>(Target); Animal && Tool != I::None)
    {
        NextServerFieldAction = Now + Interval;
        if (Animal->IsCarcass()) Animal->HarvestWith(*this,Tool);
        else UGameplayStatics::ApplyDamage(Animal,Damage,GetController(),this,nullptr);
    }
    else if (auto* Zombie = Cast<ASurvivalZombie>(Target); Zombie && Tool != I::None)
    {
        NextServerFieldAction = Now + Interval;
        USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Fist, Point);
        Zombie->HitByShot(this, Damage);
    }
    else if (auto* NPC = Cast<ASurvivalResident>(Target); NPC && NPC->IsRaider() && Tool != I::None)
    {
        NextServerFieldAction = Now + Interval;
        UGameplayStatics::ApplyDamage(NPC,Damage,GetController(),this,nullptr);
    }
}

void ASurvivalCharacter::ClientGather_Implementation(int32 Timber, int32 Fiber, int32 Stone)
{
    for (const FSurvivalIngredient Resource : {FSurvivalIngredient{I::Timber, Timber}, FSurvivalIngredient{I::PlantFiber, Fiber}, FSurvivalIngredient{I::Stone, Stone}})
    {
        if (Resource.Count <= 0 || !HasRoomForExchange({}, Resource.Item, Resource.Count)) continue;
        ChangeItemCount(Resource.Item, Resource.Count);
        SyncPack();
        FieldMessage(FString::Printf(TEXT("+%d %s"), Resource.Count, SurvivalItemName(Resource.Item)));
    }
}

void ASurvivalCharacter::HammerUpgrade()
{
    FHitResult Hit;
    if (bFieldRequestPending || !FindFieldHit(Hit)) return;
    auto* Chunk = Cast<ASurvivalBuildChunk>(Hit.GetActor());
    const auto* Piece = Chunk ? Chunk->FindFinished(Hit) : nullptr;
    const auto* Next = Piece ? Piece->NextTier() : nullptr;
    if (!Next) return;
    if (GetItemCount(Next->Material) < Next->Cost)
    {
        FieldMessage(Piece->UpgradePrompt());
        return;
    }
    bFieldRequestPending = true;
    ToolSwingStart = GetWorld()->GetTimeSeconds();
    PendingFieldItem = Next->Material;
    PendingMaterialCount = Next->Cost;
    ChangeItemCount(Next->Material, -Next->Cost);
    SyncPack();
    ServerHammer(Chunk, Piece->StructureId, Piece->Tier, FVector_NetQuantize10(Hit.ImpactPoint));
}

void ASurvivalCharacter::ServerHammer_Implementation(ASurvivalBuildChunk* Chunk, int32 Id, int32 Tier, FVector_NetQuantize10 Point)
{
    FHitResult Hit;
    const bool bOK = IsValid(Chunk) && HealthPoints > 0 && ConfirmFieldContact(*this, Point, Hit)
        && Hit.GetActor() == Chunk && Chunk->Upgrade(Hit, Id, Tier);
    ClientFieldResult(bOK, static_cast<uint8>(I::None));
}

void ASurvivalCharacter::ServerUseBuiltPiece_Implementation(ASurvivalBuildChunk* Chunk, int32 Id, uint8 Action, FVector_NetQuantize10 Point)
{
    bool bOK = false;
    FHitResult Hit;
    if (HealthPoints > 0 && IsValid(Chunk) && ConfirmFieldContact(*this, Point, Hit) && Hit.GetActor() == Chunk)
    {
        const auto* Piece = Chunk->FindFinished(Hit);
        if (Piece && Piece->StructureId == Id && Piece->Tier != INDEX_NONE)
        {
            if (Action == 0) bOK = Chunk->TryToggleDoor(Hit, GetActorLocation());
            if (Action == 1 && (bOK = Chunk->TryInstallDoor(Hit))) USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Metal, Point);
            if (Action == 2)
            {
                FSurvivalMaterials Reserved = Piece->RepairCost();
                bOK = Chunk->RepairFinished(Hit, Reserved, 30);
            }
        }
    }
    ClientFieldResult(bOK, static_cast<uint8>(I::None));
}
