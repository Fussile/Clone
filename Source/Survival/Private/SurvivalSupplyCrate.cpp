#include "SurvivalSupplyCrate.h"
#include "Misc/Crc.h"
#include "SurvivalGear.h"
#include "SurvivalWeaponMods.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/Character.h"
#include "SurvivalGameMode.h"
#include "SurvivalLootBudget.h"
#include "UObject/ConstructorHelpers.h"

ASurvivalSupplyCrate::ASurvivalSupplyCrate()
{
    bReplicates = true;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrateMesh"));
    SetRootComponent(Mesh);
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube.Succeeded())
    {
        Mesh->SetStaticMesh(Cube.Object);
    }
}

void ASurvivalSupplyCrate::BeginPlay()
{
    Super::BeginPlay();
    if (IsPlayerStorage()) RefreshStorageModel();
    if (bDropped || IsPlayerStorage()) return;
    // Resource parcels in existing maps predate the salvage property.
    const FString Parcel = GetLootId().ToString();
    if (Parcel.StartsWith(TEXT("CrossroadsForage_")))
        Salvage = Parcel.EndsWith(TEXT("_stone")) ? ESurvivalSalvage::Geode : ESurvivalSalvage::Wood;

    const UStaticMesh* CrateAsset = Mesh->GetStaticMesh();
    if ((bContainsSidearm || bContainsRifle) && CrateAsset &&
        CrateAsset->GetPathName() == TEXT("/Engine/BasicShapes/Cube.Cube"))
    {
        if (UMaterialInterface* Steel = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Art/Crossroads/Building/M_DefenseSteel.M_DefenseSteel")))
        {
            Mesh->SetMaterial(0, Steel);
        }
    }

    if (ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
    {
        Mode->RegisterScavengeObject(*this);
    }
    else if (HasAuthority())
    {
        SetLootCycle(GetTypeHash(GetLootId()), nullptr);
    }
}

void ASurvivalSupplyCrate::EndPlay(const EEndPlayReason::Type Reason)
{
    if (ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
    {
        Mode->UnregisterScavengeObject(*this);
    }
    Super::EndPlay(Reason);
}

void ASurvivalSupplyCrate::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ASurvivalSupplyCrate, bWorldPresent);
    DOREPLIFETIME(ASurvivalSupplyCrate, bLootAvailable);
    DOREPLIFETIME(ASurvivalSupplyCrate, bWasSearched);
    DOREPLIFETIME(ASurvivalSupplyCrate, bTankDrained);
    DOREPLIFETIME(ASurvivalSupplyCrate, LootProfile);
    DOREPLIFETIME(ASurvivalSupplyCrate, StorageKind);
}

FName ASurvivalSupplyCrate::GetLootId() const
{
    // The regional baker supplies a unique tag that survives World Partition streaming.
    return Tags.IsEmpty() ? FName(*GetPathName()) : Tags[0];
}

int32* FSurvivalLoot::StackCount(ESurvivalItem Item)
{
    if (IsWorkshopItem(Item)) return &Items.WorkshopStacks[WorkshopIndex(Item)];
    switch (Item)
    {
    case ESurvivalItem::Timber: return &Materials.Timber;
    case ESurvivalItem::Stone: return &Materials.Stone;
    case ESurvivalItem::Food: return &Items.Food;
    case ESurvivalItem::Water: return &Items.Water;
    case ESurvivalItem::Cloth: return &Items.Cloth;
    case ESurvivalItem::Bandage: return &Items.Bandages;
    case ESurvivalItem::FieldDressing: return &Items.FieldDressings;
    case ESurvivalItem::Rounds: return &Items.Rounds;
    case ESurvivalItem::RifleRounds: return &Items.RifleRounds;
    case ESurvivalItem::Arrows: return &Items.Arrows;
    case ESurvivalItem::Bolts: return &Items.Bolts;
    case ESurvivalItem::TimberDoor: return &Items.TimberDoors;
    case ESurvivalItem::BuilderGuide: return &Items.BuilderGuides;
    case ESurvivalItem::ScavengerNotes: return &Items.ScavengerNotes;
    case ESurvivalItem::DressingSchematic: return &Items.DressingSchematics;
    default:
        const int32 Part = FSurvivalWeaponAssembly::PartIndex(Item);
        if (Part != INDEX_NONE) return &Items.RifleParts[Part];
        const int32 SidearmPart = FSurvivalWeaponAssembly::PartIndex(Item, ESurvivalItem::Sidearm);
        return SidearmPart != INDEX_NONE ? &Items.SidearmParts[SidearmPart] : nullptr;
    }
}

int32 FSurvivalLoot::Count(ESurvivalItem Item) const
{
    if (IsAttachmentItem(Item)) return LooseAttachment == static_cast<uint8>(Item) ? 1 : 0;
    if (Item == ESurvivalItem::None) return GearIndex != INDEX_NONE ? 1 : 0;
    if (Item == ESurvivalItem::Rifle) return bRifle ? 1 : 0;
    if (Item == ESurvivalItem::Sidearm) return bSidearm ? 1 : 0;
    FSurvivalLoot Copy = *this;
    const int32* Stack = Copy.StackCount(Item);
    return Stack ? *Stack : 0;
}

bool FSurvivalLoot::IsEmpty() const
{
    if (IsAttachmentItem(static_cast<ESurvivalItem>(LooseAttachment))) return false;
    for (const int32 Count : Items.WorkshopStacks)
        if (Count > 0) return false;
    if (GearIndex != INDEX_NONE || !Materials.IsEmpty() || bSidearm || bRifle || Items.Food || Items.Water || Items.Cloth
        || Items.Bandages || Items.Rounds || Items.TimberDoors || Items.RifleRounds || Items.BuilderGuides
        || Items.Arrows || Items.Bolts || Items.ScavengerNotes || Items.DressingSchematics || Items.FieldDressings)
    {
        return false;
    }
    for (int32 Slot = 0; Slot < FSurvivalWeaponAssembly::PartCount; ++Slot)
    {
        if (Items.RifleParts[Slot] > 0 || Items.SidearmParts[Slot] > 0)
        {
            return false;
        }
    }
    return true;
}

FSurvivalLoot ASurvivalSupplyCrate::GetAuthoredLoot() const
{
    FSurvivalLoot Loot;
    if (LootProfile == ESurvivalLootProfile::Storage) return Loot;
    if (LootProfile == ESurvivalLootProfile::Authored)
    {
        Loot.Materials = {FMath::Max(0, TimberAmount), FMath::Max(0, StoneAmount)};
        Loot.Items.Food = FMath::Max(0, FoodAmount);
        Loot.Items.Water = FMath::Max(0, WaterAmount);
        Loot.Items.Cloth = FMath::Max(0, ClothAmount);
        Loot.Items.Bandages = FMath::Max(0, BandageAmount);
    }
    Loot.Items.BuilderGuides = FMath::Max(0, BuilderGuideAmount);
    Loot.Items.ScavengerNotes = FMath::Max(0, ScavengerNotesAmount);
    Loot.Items.DressingSchematics = FMath::Max(0, DressingSchematicAmount);
    if (RiflePartSlot >= 0 && RiflePartSlot < FSurvivalWeaponAssembly::PartCount)
        ++Loot.Items.RifleParts[RiflePartSlot];

    if (LootProfile == ESurvivalLootProfile::Vehicle || LootProfile == ESurvivalLootProfile::Mailbox)
        return Loot;

    Loot.bSidearm = bContainsSidearm;
    Loot.bRifle = bContainsRifle;
    Loot.SidearmQuality = FSurvivalWeaponAssembly::FactoryQuality;
    Loot.RifleQuality = FSurvivalWeaponAssembly::FactoryQuality;
    if (bContainsSidearm) Loot.Items.Rounds = 8;
    if (bContainsRifle)
    {
        Loot.Items.RifleRounds = 8;
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(SurvivalGear); ++Index)
            if (FCString::Strcmp(SurvivalGear[Index].Id, TEXT("hard_hat")) == 0) Loot.GearIndex = Index;
    }
    return Loot;
}

FString ASurvivalSupplyCrate::GetLootName() const
{
    if (IsPlayerStorage()) return SurvivalItemName(static_cast<ESurvivalItem>(StorageKind));
    if (!LootName.IsEmpty()) return LootName;
    switch (LootProfile)
    {
    case ESurvivalLootProfile::Vehicle: return TEXT("vehicle");
    case ESurvivalLootProfile::Mailbox: return TEXT("mailbox");
    case ESurvivalLootProfile::Storage: return TEXT("storage chest");
    case ESurvivalLootProfile::Dropped: return TEXT("dropped supplies");
    default: return TEXT("supply crate");
    }
}

bool ASurvivalSupplyCrate::IsStarterWeaponCase() const
{
    return ActorHasTag(TEXT("CrossroadsRegion_south-services_sidearm")) || ActorHasTag(TEXT("CrossroadsStationSidearm"));
}

int32 ASurvivalSupplyCrate::GetSlotCapacity() const
{
    if (bStockAllGear) return UE_ARRAY_COUNT(SurvivalGear);
    if (IsStarterWeaponCase()) return MaxLootSlots;
    if (bDropped) return 4;
    if (LootProfile == ESurvivalLootProfile::Mailbox) return 4;
    if (LootProfile == ESurvivalLootProfile::Vehicle) return 36;
    return ChestSlots;
}

float ASurvivalSupplyCrate::GetSearchDuration() const
{
    const FVector Extent = Mesh->Bounds.BoxExtent;
    const double Length = Extent.GetMax() * 2.0;
    const double Seconds = FMath::Clamp(0.35 + Length / 125.0, 0.65, 6.0);
    if (LootProfile == ESurvivalLootProfile::Vehicle) return FMath::Max(4.0, Seconds);
    if (LootProfile == ESurvivalLootProfile::Mailbox) return FMath::Min(1.0, Seconds);
    return Seconds;
}

void ASurvivalSupplyCrate::PopulateSlots(const FSurvivalLoot& Loot)
{
    int32 Capacity=GetSlotCapacity();
    if (bDropped)
    {
        int32 Stacks=0;
        for (int32 Id=0; Id<static_cast<int32>(ESurvivalItem::Count); ++Id)
        {
            const auto Item=static_cast<ESurvivalItem>(Id);
            const int32 Count=Loot.Count(Item);
            if (Count>0) Stacks+=FMath::DivideAndRoundUp(Count,SurvivalItemMaxStack(Item));
        }
        Capacity=FMath::Clamp(Stacks,Capacity,MaxLootSlots);
    }
    State.Slots.SetNum(Capacity);
    if (bStockAllGear)
    {
        static_assert(UE_ARRAY_COUNT(SurvivalGear) <= MaxLootSlots);
        for (int32 Index = 0; Index < State.Slots.Num(); ++Index)
        {
            FSurvivalLootSlot& Slot = State.Slots[Index];
            Slot.GearIndex = Index;
            Slot.Quality=FMath::Clamp(1+Index*31,1,999);
            Slot.Count = 1;
        }
        return;
    }
    int32 NextSlot = 0;
    if (IsStarterWeaponCase())
    {
        static_assert(UE_ARRAY_COUNT(Arsenal) + WeaponModCount + UE_ARRAY_COUNT(AmmoLoads) + 2 + 9 <= MaxLootSlots);
        for (int32 Model = 0; Model < UE_ARRAY_COUNT(Arsenal); ++Model)
        {
            auto& Entry = State.Slots[NextSlot++];
            Entry.ItemId = static_cast<uint8>(Arsenal[Model].Family);
            Entry.Count = 1;
            Entry.Quality = FSurvivalWeaponAssembly::MaxQuality;
            Entry.Firearm = Model;
            Entry.InstalledMods = Model == 1 ? (1ull << FactoryScope) : 0;
        }
        for (int32 Mod = 0; Mod < WeaponModCount; ++Mod)
        {
            auto& Entry = State.Slots[NextSlot++];
            Entry.ItemId = static_cast<uint8>(AttachmentItem(Mod));
            Entry.Count = 1;
        }
        const auto AddAmmo = [&](ESurvivalItem Ammo)
        {
            auto& Entry = State.Slots[NextSlot++];
            Entry.ItemId = static_cast<uint8>(Ammo);
            Entry.Count = SurvivalItemMaxStack(Ammo);
        };
        AddAmmo(ESurvivalItem::Arrows);
        AddAmmo(ESurvivalItem::Bolts);
        for (const FAmmoLoad& Cartridge : AmmoLoads) AddAmmo(Cartridge.Item);
        for (int32 Part = static_cast<int32>(ESurvivalItem::WoodenStave); Part <= static_cast<int32>(ESurvivalItem::CrossbowLatch); ++Part)
        {
            auto& Entry = State.Slots[NextSlot++];
            Entry.ItemId = static_cast<uint8>(Part);
            Entry.Count = 1;
            Entry.Quality = 500;
        }
        return;
    }
    for (uint8 Id = 0; Id < static_cast<uint8>(ESurvivalItem::Count) && NextSlot < State.Slots.Num(); ++Id)
    {
        const auto Item = static_cast<ESurvivalItem>(Id);
        const int32 Limit = SurvivalItemMaxStack(Item);
        int32 Count = Loot.Count(Item);
        while (Count > 0 && NextSlot < State.Slots.Num())
        {
            FSurvivalLootSlot& Entry = State.Slots[NextSlot++];
            if (Item==ESurvivalItem::GeneratorKit) Entry.Generator = Loot.Generator;
            Entry.ItemId = Id;
            Entry.Count = FMath::Min(Count, Limit);
            Count -= Entry.Count;
            if (Item == ESurvivalItem::None) { Entry.GearIndex = Loot.GearIndex; Entry.Quality=Loot.GearQuality; Entry.Dye=Loot.Dye; }
            else if (Item == ESurvivalItem::Sidearm) Entry.Quality = Loot.SidearmQuality;
            else if (Item == ESurvivalItem::Rifle) Entry.Quality = Loot.RifleQuality;
            else if (SurvivalItemHasQuality(Item))
            {
                const int32 Part = FSurvivalWeaponAssembly::PartIndex(Item);
                Entry.Quality = Part != INDEX_NONE ? FSurvivalWeaponAssembly::SpareQuality(Part) : 40;
            }
        }
    }
}

bool ASurvivalSupplyCrate::FinishSearch(int32 GameStage)
{
    if (!IsSearchable() || !HasAuthority() || !bWorldPresent || bWasSearched) return false;
    FRandomStream Random(LootSeed);
    Random.RandRange(1, 100); // Match the occupancy draw at the start of this loot cycle.
    PopulateSlots(GetAuthoredLoot());
    int32 FilledSlots = 0;
    for (const auto& Slot : State.Slots)
    {
        if (Slot.IsEmpty()) continue;
        ++FilledSlots;
    }

    auto Rolled = SurvivalLootBudget::Roll(LootProfile, GameStage, MinimumLootValue, LootDifficultyMultiplier,
        State.Slots.Num() - FilledSlots, Random, State.Slots);
    for (int32 Index = 0; Index < Rolled.Num(); ++Index)
        State.Slots[FilledSlots + Index] = Rolled[Index];

    if (LootProfile != ESurvivalLootProfile::Authored)
    {
        for (int32 Index = State.Slots.Num() - 1; Index > 0; --Index)
            State.Slots.Swap(Index, Random.RandRange(0, Index));
    }
    State.bSearched = true;
    UpdateLootState();
    return true;
}

void ASurvivalSupplyCrate::SetLootCycle(int32 Seed, const FSurvivalScavengeState* Previous)
{
    if (IsPlayerStorage()) return;
    LootSeed = Seed;
    FRandomStream Random(Seed);
    const bool bOccupied = Random.RandRange(1, 100) <= SpawnChancePercent;
    State = Previous ? *Previous : FSurvivalScavengeState{};
    bTankDrained = State.bSiphoned;
    if (!Previous) State.Health = MaxHealth;
    if (!IsSearchable())
    {
        State.Slots.Reset();
        State.bSearched = false;
    }
    bWorldPresent = bOccupied && State.Health > 0.0f;
    bWasSearched = State.bSearched;
    bLootAvailable = State.Slots.ContainsByPredicate([](const auto& Slot){ return !Slot.IsEmpty(); });
    ++LootRevision;
    OnRep_WorldPresence();
    ForceNetUpdate();
}

bool ASurvivalSupplyCrate::Siphon()
{
    if (!HasAuthority() || !HasSalvageFuel()) return false;
    State.bSiphoned = bTankDrained = true;
    RememberState();
    return true;
}

void ASurvivalSupplyCrate::OnRep_WorldPresence()
{
    Mesh->SetVisibility(bWorldPresent, true);
    SetActorEnableCollision(bWorldPresent);
}

void ASurvivalSupplyCrate::RememberState()
{
    if (ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
    {
        Mode->RememberScavengeObject(GetLootId(), State);
    }
    ForceNetUpdate();
}

void ASurvivalSupplyCrate::UpdateLootState()
{
    bWasSearched = State.bSearched;
    bLootAvailable = State.Slots.ContainsByPredicate([](const auto& Slot){ return !Slot.IsEmpty(); });
    ++LootRevision;
    if (!bDropped && !IsPlayerStorage()) RememberState();
    else ForceNetUpdate();
}

void ASurvivalSupplyCrate::InitializeStorage(ESurvivalItem Kind)
{
    SetReplicateMovement(true);
    StorageKind = static_cast<uint8>(Kind);
    LootProfile = ESurvivalLootProfile::Storage;
    State.bSearched = true;
    State.Health = MaxHealth;
    State.Slots.SetNum(Kind == ESurvivalItem::SmallBox ? 8 : Kind == ESurvivalItem::Locker ? 32 : ChestSlots);
    UpdateLootState();
}

void ASurvivalSupplyCrate::RefreshStorageModel()
{
    if (!IsPlayerStorage() || StorageModel) return;
    const TCHAR* Path = StorageKind == static_cast<uint8>(ESurvivalItem::Locker)
        ? TEXT("/Game/Art/Crossroads/World/Props/OfficeFiles/SM_OfficeFiles.SM_OfficeFiles")
        : TEXT("/Game/Art/Crossroads/World/Props/ScavengeCrate/SM_ScavengeCrate.SM_ScavengeCrate");
    auto* Asset = LoadObject<UStaticMesh>(nullptr,Path,nullptr,LOAD_NoWarn);
    if (!Asset) return;
    // Keep the cube as the interaction volume. Fit the baked model inside it regardless of source pivot.
    const auto Box = Asset->GetBounds();
    const FVector Fit(50./FMath::Max(1.,Box.BoxExtent.X),50./FMath::Max(1.,Box.BoxExtent.Y),50./FMath::Max(1.,Box.BoxExtent.Z));
    StorageModel = NewObject<UStaticMeshComponent>(this);
    AddInstanceComponent(StorageModel);
    StorageModel->SetupAttachment(Mesh);
    StorageModel->SetStaticMesh(Asset);
    StorageModel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    StorageModel->SetRelativeScale3D(Fit);
    StorageModel->SetRelativeLocation(-Box.Origin*Fit);
    StorageModel->RegisterComponent();
    Mesh->SetVisibility(false);
}

bool ASurvivalSupplyCrate::Deposit(int32 Index, const FSurvivalLootSlot& Goods)
{
    if (!HasAuthority() || !IsPlayerStorage() || !bWorldPresent || Goods.IsEmpty() || !State.Slots.IsValidIndex(Index))
        return false;
    const int32 Limit = Goods.GearIndex == INDEX_NONE ? SurvivalItemMaxStack(Goods.Item()) : MAX_int32;
    if (Goods.Count > Limit) return false;
    auto& To = State.Slots[Index];
    if (To.IsEmpty()) To = Goods;
    else
    {
        if (Limit <= 1 || To.ItemId != Goods.ItemId || To.GearIndex != Goods.GearIndex || To.Quality != Goods.Quality ||
            To.Dye != Goods.Dye || Goods.Count > Limit - To.Count) return false;
        To.Count += Goods.Count;
    }
    UpdateLootState();
    return true;
}

void ASurvivalSupplyCrate::MoveLoot(int32 From, int32 To, bool bSplit)
{
    if (!HasAuthority() || !bWasSearched || From == To || !State.Slots.IsValidIndex(From) || !State.Slots.IsValidIndex(To))
        return;
    FSurvivalLootSlot& Source = State.Slots[From];
    FSurvivalLootSlot& Target = State.Slots[To];
    if (Source.IsEmpty()) return;
    const int32 Limit = Source.GearIndex != INDEX_NONE ? MAX_int32 : SurvivalItemMaxStack(Source.Item());
    const int32 Amount = bSplit ? (Source.Count + 1) / 2 : Source.Count;
    if (Target.IsEmpty())
    {
        Target = Source;
        Target.Count = Amount;
        Source.Count -= Amount;
    }
    else if (Target.ItemId == Source.ItemId && Target.GearIndex == Source.GearIndex &&
        Target.Quality == Source.Quality && Target.Dye==Source.Dye && Limit > 1)
    {
        const int32 Transfer = FMath::Min(Limit - Target.Count, Amount);
        if (Transfer <= 0) return;
        Target.Count += Transfer;
        Source.Count -= Transfer;
    }
    else if (!bSplit) Swap(Source, Target);
    else return;
    if (Source.IsEmpty()) Source = {};
    UpdateLootState();
}

TArray<FSurvivalLootSlot> ASurvivalSupplyCrate::TakeLoot(const TArray<int32>& Indices)
{
    TArray<FSurvivalLootSlot> Taken;
    if (!HasAuthority() || !bWasSearched || !bLootAvailable || Indices.Num() > MaxLootSlots) return Taken;
    for (int32 Index : Indices)
    {
        if (!State.Slots.IsValidIndex(Index) || State.Slots[Index].IsEmpty()) continue;
        Taken.Add(State.Slots[Index]);
        State.Slots[Index] = {};
    }
    if (!Taken.IsEmpty())
    {
        UpdateLootState();
        if (bDropped && !bLootAvailable) Destroy();
    }
    return Taken;
}

FSurvivalLoot ASurvivalSupplyCrate::GetBreakdown() const
{
    FSurvivalLoot Loot;
    switch (Salvage)
    {
    case ESurvivalSalvage::Wood:
        Loot.Materials.Timber = 2;
        if (GetLootId().ToString().StartsWith(TEXT("CrossroadsForage_")))
            *Loot.StackCount(ESurvivalItem::PlantFiber) = 1;
        break;
    case ESurvivalSalvage::Masonry: Loot.Materials.Stone = 2; break;
    case ESurvivalSalvage::Geode:
    {
        Loot.Materials.Stone = 1;
        const auto Ore = FCrc::StrCrc32(*GetLootId().ToString()) % 2 ? ESurvivalItem::IronOre : ESurvivalItem::CopperOre;
        *Loot.StackCount(Ore) = 1;
        break;
    }
    case ESurvivalSalvage::Trash:
        *Loot.StackCount(ESurvivalItem::Plastic) = 2;
        *Loot.StackCount(ESurvivalItem::ScrapIron) = 1;
        break;
    case ESurvivalSalvage::Machinery:
        *Loot.StackCount(ESurvivalItem::MachineSpring) = 1;
        *Loot.StackCount(ESurvivalItem::ScrapIron) = 2;
        break;
    case ESurvivalSalvage::Metal: *Loot.StackCount(ESurvivalItem::ScrapIron) = 1; break;
    default: break;
    }
    return Loot;
}

float ASurvivalSupplyCrate::TakeDamage(float Damage, const FDamageEvent&, AController*, AActor*)
{
    if (!HasAuthority() || !bWorldPresent || !FMath::IsFinite(Damage) || Damage <= 0.0f)
    {
        return 0.0f;
    }
    const float Applied = FMath::Min(Damage, State.Health);
    State.Health -= Applied;
    if (State.Health <= 0.0f)
    {
        State.Slots.Reset();
        ++LootRevision;
        bWorldPresent = bLootAvailable = false;
        OnRep_WorldPresence();
        if (Salvage != ESurvivalSalvage::None)
        {
            FVector Base = Mesh->Bounds.Origin;
            Base.Z += 14.f - Mesh->Bounds.BoxExtent.Z;
            SpawnDrop(GetWorld(), FTransform(FQuat::Identity, Base, FVector(.3,.3,.24)),
                GetBreakdown(), nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
        }
    }
    if (IsPlayerStorage())
    {
        if (!bWorldPresent) Destroy();
        else ForceNetUpdate();
    }
    else RememberState();
    return Applied;
}

bool ASurvivalSupplyCrate::DropHarvest(ACharacter& Owner,const FVector& Point,const FSurvivalLoot& Loot)
{
    return Owner.HasAuthority() && !Loot.IsEmpty() &&
        SpawnDrop(Owner.GetWorld(), FTransform(FQuat::Identity,Point,FVector(.3,.3,.24)),Loot,&Owner,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
}

bool ASurvivalSupplyCrate::Drop(ACharacter& Owner, const FSurvivalLoot& Loot)
{
    if (!Owner.HasAuthority() || Loot.IsEmpty()) return false;
    UWorld* World = Owner.GetWorld();
    const FVector Start = Owner.GetActorLocation();
    const FVector Ahead = Start + Owner.GetActorForwardVector() * 85;
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(DropLoot), false, &Owner);
    if (World->LineTraceTestByChannel(Start, Ahead, ECC_Visibility, Query) ||
        !World->LineTraceSingleByChannel(Hit, Ahead, Ahead - FVector(0,0,250), ECC_Visibility, Query))
        return false;
    const FTransform Pose(FQuat::Identity, Hit.ImpactPoint + FVector(0,0,12), FVector(.3,.3,.24));
    return SpawnDrop(World, Pose, Loot, &Owner, ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding);
}

bool ASurvivalSupplyCrate::SpawnDrop(UWorld* World, const FTransform& Pose, const FSurvivalLoot& Loot,
    APawn* InstigatorPawn, ESpawnActorCollisionHandlingMethod CollisionHandling)
{
    auto* Crate = World->SpawnActorDeferred<ASurvivalSupplyCrate>(StaticClass(), Pose, nullptr,
        InstigatorPawn, CollisionHandling);
    if (!Crate) return false;
    Crate->bDropped = true;
    Crate->LootProfile = ESurvivalLootProfile::Dropped;
    Crate->PopulateSlots(Loot);
    Crate->State.bSearched = Crate->bWasSearched = true;
    Crate->bLootAvailable = true;
    Crate->State.Health = Crate->MaxHealth;
    Crate->bWorldPresent = true;
    Crate->FinishSpawning(Pose);
    return IsValid(Crate);
}
