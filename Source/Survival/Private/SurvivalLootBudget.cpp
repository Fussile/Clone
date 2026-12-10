#include "SurvivalLootBudget.h"

#include "SurvivalGear.h"
#include "SurvivalWeaponMods.h"

namespace
{
using EItem = ESurvivalItem;

struct FItemValue
{
    EItem Item;
    int32 BaseValue;
    int32 QualitySteps;
};

constexpr FItemValue Values[] = {
    {EItem::Sidearm, 100, 3}, {EItem::Food, 8, 0}, {EItem::Water, 6, 0},
    {EItem::Bandage, 14, 0}, {EItem::Timber, 2, 0}, {EItem::Stone, 2, 0},
    {EItem::Cloth, 1, 0}, {EItem::Rounds, 1, 0}, {EItem::TimberDoor, 9, 0},
    {EItem::Rifle, 165, 3}, {EItem::RifleRounds, 2, 0}, {EItem::BuilderGuide, 23, 0},
    {EItem::ScavengerNotes, 25, 0}, {EItem::DressingSchematic, 28, 0}, {EItem::FieldDressing, 24, 0},
    {EItem::RifleStock, 28, 12}, {EItem::RifleReceiver, 50, 12}, {EItem::RifleBarrel, 36, 12},
    {EItem::RifleMagazine, 35, 12}, {EItem::SidearmGrip, 18, 12}, {EItem::SidearmFrame, 33, 12},
    {EItem::SidearmBarrel, 27, 12}, {EItem::SidearmSlide, 24, 12},
    {EItem::GripWrap, 10, 0},
    {EItem::BarrelWeight, 18, 0},
    {EItem::IRSight, 90, 0},
    {EItem::VariableScope, 75, 0},
    {EItem::GreenLaser, 23, 0},
    {EItem::RedLaser, 20, 0},
    {EItem::IRLaser, 35, 0},
    {EItem::Bipod, 32, 0},
    {EItem::Suppressor, 60, 0},
    {EItem::MuzzleBrake, 28, 0},
    {EItem::ExtendedMagazine, 36, 0},
    {EItem::QuickMagazine, 30, 0},
    {EItem::Sling, 12, 0},
    {EItem::FasterBolt, 45, 0},
    {EItem::Flashlight, 18, 0},
    {EItem::IRIlluminator, 42, 0},
    {EItem::LightStock, 36, 0},
    {EItem::CloseQuartersStock, 42, 0},
    {EItem::HeavyStock, 50, 0},
    {EItem::ThermalSight, 110, 0},
    {EItem::FactoryScope, 55, 0},
    {EItem::ReflexSight, 35, 0},
    {EItem::BurstTrigger, 65, 0},
    {EItem::AutoTrigger, 85, 0},
    {EItem::None, 0, 0},
    {EItem::BowBinding, 12, 0},
    {EItem::BowSight, 45, 0},
    {EItem::KnifeWrap, 8, 0},
    {EItem::KnifeBalance, 18, 0},
    {EItem::PrimitiveBow, 15, 8},
    {EItem::WoodenBow, 38, 6},
    {EItem::CompoundBow, 95, 4},
    {EItem::Crossbow, 110, 4},
    {EItem::Knife, 22, 6},
    {EItem::Arrows, 2, 0},
    {EItem::Bolts, 3, 0},
    {EItem::WoodenStave, 15, 12},
    {EItem::WoodenString, 8, 12},
    {EItem::CompoundRiser, 30, 12},
    {EItem::CompoundLimbs, 24, 12},
    {EItem::CompoundCams, 20, 12},
    {EItem::CrossbowStock, 25, 12},
    {EItem::CrossbowProd, 28, 12},
    {EItem::CrossbowString, 12, 12},
    {EItem::CrossbowLatch, 22, 12},
    {EItem::IronOre, 3, 0},
    {EItem::CopperOre, 4, 0},
    {EItem::ScrapIron, 2, 0},
    {EItem::TinScrap, 4, 0},
    {EItem::IronIngot, 9, 0},
    {EItem::CopperIngot, 12, 0},
    {EItem::BronzeIngot, 21, 0},
    {EItem::MachineSpring, 6, 0},
    {EItem::Gear, 10, 0},
    {EItem::SalvageTools, 22, 0},
    {EItem::FieldCrucible, 26, 0},
    {EItem::FilterPump, 65, 0},
    {EItem::EmptyBottle, 2, 0},
    {EItem::RawWater, 3, 0},
    {EItem::StrainedWater, 4, 0},
    {EItem::PlantFiber, 1, 0},
    {EItem::Plastic, 2, 0},
    {EItem::Steel, 25, 0},
    {EItem::Hammer, 12, 0},
    {EItem::StoneAxe, 12, 0},
    {EItem::StoneSpear, 14, 0},
    {EItem::Bedroll, 12, 0},
    {EItem::FiberShirt, 10, 0},
    {EItem::FiberPants, 10, 0},
    {EItem::ChemSet, 65, 0},
    {EItem::MachineBench, 72, 0},
    {EItem::Forge, 45, 0},
    {EItem::Campfire, 10, 0},
    {EItem::Stove, 50, 0},
    {EItem::Printer, 80, 0},
    {EItem::Catalyst, 16, 0},
    {EItem::Decanter, 12, 0},
    {EItem::Chamber, 23, 0},
    {EItem::Lathe, 25, 0},
    {EItem::Sawmill, 24, 0},
    {EItem::Mill, 28, 0},
    {EItem::Bellows, 19, 0},
    {EItem::Mold, 15, 0},
    {EItem::Pot, 10, 0},
    {EItem::Grill, 16, 0},
    {EItem::Oven, 25, 0},
    {EItem::PowerSupply, 25, 0},
    {EItem::Filament, 5, 0},
    {EItem::ToughFilament, 12, 0},
    {EItem::FuelCell, 6, 0},
    {EItem::GrilledMeal, 16, 0},
    {EItem::OvenMeal, 16, 0},
    {EItem::ToolManual, 35, 0},
    {EItem::ScienceManual, 35, 0},
    {EItem::SteelManual, 35, 0},
    {EItem::PannierRack, 24, 0}, {EItem::TouringGears, 40, 0},
    {EItem::ScooterBasket, 24, 0}, {EItem::RegenBrake, 40, 0},
    {EItem::RailReflex, 42, 0}, {EItem::HoloSight, 55, 0},
    {EItem::Pick, 36, 0}, {EItem::Hatchet, 30, 0}, {EItem::FireAxe, 55, 0},
    {EItem::Shovel, 25, 0}, {EItem::Chainsaw, 110, 0},
    {EItem::Fasteners, 3, 0}, {EItem::CopperWire, 5, 0}, {EItem::BindingTape, 4, 0},
    {EItem::MagnumRounds, 4, 0}, {EItem::Shells, 4, 0}, {EItem::Foregrip, 25, 0},
    {EItem::ExtendedTube, 32, 0}, {EItem::PumpActionKit, 38, 0},
    {EItem::Benzine, 12, 0}, {EItem::PedalAssist, 68, 0}, {EItem::ElectricDrive, 92, 0},
    {EItem::Splint, 14, 0}, {EItem::Cast, 38, 0}, {EItem::Antibiotics, 32, 0}, {EItem::TraumaKit, 55, 0},
    {EItem::Epinephrine, 34, 0}, {EItem::Amphetamines, 28, 0}, {EItem::Vicodin, 32, 0}, {EItem::EnergyDrink, 12, 0}, {EItem::Cigarettes, 8, 0}, {EItem::Beer, 10, 0},
    {EItem::PistolHP, 4, 0},
    {EItem::PistolAP, 4, 0},
    {EItem::MagnumHP, 4, 0},
    {EItem::MagnumAP, 4, 0},
    {EItem::CarbineFMJ, 4, 0},
    {EItem::CarbineHP, 4, 0},
    {EItem::CarbineAP, 4, 0},
    {EItem::HeavyRifleHP, 4, 0},
    {EItem::HeavyRifleAP, 4, 0},
    {EItem::MassiveFMJ, 9, 0},
    {EItem::MassiveAP, 9, 0},
    {EItem::MassiveAPI, 9, 0},
    {EItem::MassiveAPIHE, 9, 0},
    {EItem::ShotgunBuckshot, 4, 0},
    {EItem::ShotgunIncendiary, 4, 0},
    {EItem::Bed, 24, 0},
    {EItem::Chair, 8, 0},
    {EItem::Table, 14, 0},
    {EItem::ClaimBlock, 40, 0},
    {EItem::SmallBox, 10, 0},
    {EItem::StorageCrate, 18, 0},
    {EItem::Locker, 32, 0},
    {EItem::WorkLamp, 20, 0},
    {EItem::BaseBattery, 32, 0},
    {EItem::SolarKit, 50, 0},
    {EItem::GeneratorKit, 65, 0},
    {EItem::RawMeat, 3, 0},
    {EItem::AnimalFat, 2, 0},
    {EItem::Bone, 2, 0},
    {EItem::Hide, 4, 0},
    {EItem::Fur, 5, 0},
    {EItem::Antler, 6, 0},
    {EItem::Feathers, 1, 0},
    {EItem::Snakeskin, 5, 0},
    {EItem::InfectedTissue, 2, 0},
    {EItem::RoastGame, 9, 0},
    {EItem::GameStew, 18, 0},
    {EItem::SiphonKit, 20, 0}, {EItem::RawBenzine, 6, 0},
};
static_assert(UE_ARRAY_COUNT(Values) == static_cast<int32>(EItem::Count));
static_assert([]{
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Values); ++Index)
        if (static_cast<int32>(Values[Index].Item) != Index || (Values[Index].Item != EItem::None && Values[Index].BaseValue <= 0)) return false;
    return true;
}(), "Every loot item needs a positive value in enum order.");

struct FPoolEntry
{
    EItem Item;
    int32 Weight;
    int32 MaxCount = 1;
};

constexpr FPoolEntry General[] = {
    {EItem::Cigarettes,8}, {EItem::EnergyDrink,4}, {EItem::Beer,4},
    {EItem::Food, 24, 3}, {EItem::Water, 23, 3}, {EItem::Cloth, 16, 10},
    {EItem::EmptyBottle, 9, 2}, {EItem::Plastic, 6, 3}, {EItem::Bandage, 8, 2},
    {EItem::Knife, 7}, {EItem::WoodenBow, 5}, {EItem::CompoundBow, 2}, {EItem::Crossbow, 2},
    {EItem::Arrows, 9, 8}, {EItem::Bolts, 5, 5}, {EItem::BowSight, 2}, {EItem::BowBinding, 4},
    {EItem::KnifeWrap, 4}, {EItem::KnifeBalance, 2},
    {EItem::None, 8}, {EItem::ScavengerNotes, 3}
};
constexpr FPoolEntry Food[] = {
    {EItem::EnergyDrink,10}, {EItem::Beer,9},
    {EItem::EmptyBottle, 12, 3},
    {EItem::Food, 45, 5}, {EItem::Water, 40, 5}, {EItem::Cloth, 8, 7}
};
constexpr FPoolEntry Building[] = {
    {EItem::Fasteners, 12, 5}, {EItem::CopperWire, 7, 3}, {EItem::BindingTape, 9, 3},
    {EItem::Pick, 3}, {EItem::Hatchet, 4}, {EItem::FireAxe, 2}, {EItem::Shovel, 4}, {EItem::Chainsaw, 1},
    {EItem::ScrapIron, 30, 8}, {EItem::TinScrap, 15, 4}, {EItem::MachineSpring, 9, 3},
    {EItem::Gear, 8, 2}, {EItem::SalvageTools, 5},
    {EItem::Timber, 2, 4}, {EItem::Stone, 1, 3}, {EItem::Plastic, 16, 6}, {EItem::Pot, 3}, {EItem::Cloth, 12, 15},
    {EItem::WoodenStave, 2}, {EItem::WoodenString, 2}, {EItem::CompoundRiser, 2}, {EItem::CompoundLimbs, 2}, {EItem::CompoundCams, 2},
    {EItem::CrossbowStock, 2}, {EItem::CrossbowProd, 2}, {EItem::CrossbowString, 2}, {EItem::CrossbowLatch, 2},
    {EItem::TimberDoor, 9, 3}, {EItem::BuilderGuide, 4}
};
constexpr FPoolEntry Medical[] = {
    {EItem::Epinephrine,5}, {EItem::Amphetamines,5}, {EItem::Vicodin,6},
    {EItem::Splint,12}, {EItem::Cast,7}, {EItem::Antibiotics,10}, {EItem::TraumaKit,6}, {EItem::Bandage, 36, 4}, {EItem::FieldDressing, 16, 3}, {EItem::Water, 14, 4},
    {EItem::Cloth, 12, 12}, {EItem::DressingSchematic, 4}
};
constexpr FPoolEntry Office[] = {
    {EItem::ToolManual, 4}, {EItem::ScienceManual, 4}, {EItem::SteelManual, 4},
    {EItem::ScavengerNotes, 22}, {EItem::BuilderGuide, 20}, {EItem::Food, 14, 3},
    {EItem::Water, 16, 4}, {EItem::Cloth, 15, 10}, {EItem::None, 8}
};
constexpr FPoolEntry Vehicle[] = {
    {EItem::SiphonKit, 4}, {EItem::RawBenzine, 16, 3}, {EItem::Benzine, 4, 1}, {EItem::PedalAssist, 2}, {EItem::ElectricDrive, 1},
    {EItem::PannierRack, 2}, {EItem::TouringGears, 1}, {EItem::ScooterBasket, 2}, {EItem::RegenBrake, 1},
    {EItem::Plastic, 24, 6}, {EItem::Grill, 3}, {EItem::FuelCell, 8, 3},
    {EItem::ScrapIron, 32, 8}, {EItem::TinScrap, 12, 4}, {EItem::MachineSpring, 18, 3}, {EItem::Gear, 12, 2},
    {EItem::Water, 26, 3}, {EItem::Food, 26, 3}, {EItem::Cloth, 20, 10},
    {EItem::Bandage, 11, 3}, {EItem::None, 13}
};
constexpr FPoolEntry Mailbox[] = {
    {EItem::ScavengerNotes, 22}, {EItem::BuilderGuide, 21}, {EItem::DressingSchematic, 13},
    {EItem::Cloth, 12, 15}
};
constexpr FPoolEntry Security[] = {
    {EItem::PistolHP,2,5}, {EItem::PistolAP,2,5}, {EItem::MagnumHP,2,5}, {EItem::MagnumAP,2,5}, {EItem::CarbineFMJ,12,12}, {EItem::CarbineHP,2,5}, {EItem::CarbineAP,2,5}, {EItem::HeavyRifleHP,2,5}, {EItem::HeavyRifleAP,2,5}, {EItem::ShotgunBuckshot,2,5}, {EItem::ShotgunIncendiary,2,5},
    {EItem::MagnumRounds, 8, 7}, {EItem::Shells, 10, 6}, {EItem::Foregrip, 3}, {EItem::ExtendedTube, 2}, {EItem::PumpActionKit, 2},
    {EItem::Sidearm, 19}, {EItem::Rounds, 27, 28}, {EItem::RifleRounds, 9, 14},
    {EItem::SidearmFrame, 11}, {EItem::SidearmBarrel, 10}, {EItem::SidearmSlide, 9},
    {EItem::SidearmGrip, 9}, {EItem::Bandage, 21, 4}, {EItem::Cloth, 9, 12}, {EItem::None, 8}
};
constexpr FPoolEntry Police[] = {
    {EItem::CarbineFMJ,25,30}, {EItem::PistolHP,6,10}, {EItem::CarbineAP,4,10}, {EItem::ShotgunBuckshot,8,8}, {EItem::MagnumRounds, 7, 6}, {EItem::Shells, 12, 6}, {EItem::Foregrip, 3}, {EItem::ExtendedTube, 2}, {EItem::PumpActionKit, 2},
    {EItem::ReflexSight, 7}, {EItem::RailReflex, 3},
    {EItem::Sidearm, 115}, {EItem::Rounds, 23, 38}, {EItem::RifleRounds, 5, 12},
    {EItem::SidearmFrame, 10}, {EItem::SidearmBarrel, 9}, {EItem::SidearmSlide, 8},
    {EItem::SidearmGrip, 8}, {EItem::Bandage, 12, 4}, {EItem::Cloth, 8, 15}, {EItem::None, 8}
};
constexpr FPoolEntry Armory[] = {
    {EItem::MassiveFMJ, 2, 4}, {EItem::MassiveAP, 1, 3}, {EItem::MassiveAPI, 1, 2}, {EItem::MassiveAPIHE, 1, 2},
    {EItem::CarbineFMJ,25,30}, {EItem::PistolHP,6,10}, {EItem::CarbineAP,4,10}, {EItem::ShotgunBuckshot,8,8}, {EItem::MagnumRounds, 7, 6}, {EItem::Shells, 12, 6}, {EItem::Foregrip, 3}, {EItem::ExtendedTube, 2}, {EItem::PumpActionKit, 2},
    {EItem::RailReflex, 5}, {EItem::HoloSight, 4},
    {EItem::Rifle, 85}, {EItem::Sidearm, 62}, {EItem::Rounds, 20, 50}, {EItem::RifleRounds, 25, 55},
    {EItem::RifleReceiver, 13}, {EItem::RifleBarrel, 12}, {EItem::RifleStock, 10}, {EItem::RifleMagazine, 10},
    {EItem::Bandage, 9, 5}, {EItem::FieldDressing, 8, 3}, {EItem::Cloth, 6, 20}, {EItem::None, 14}
};

struct FProfile
{
    TConstArrayView<FPoolEntry> Entries;
    int32 BaseValue;
    int32 MinimumValue;
    float Difficulty;
    float StageRate;
    EItem GuaranteedItem = EItem::None;
};

FProfile GetProfile(ESurvivalLootProfile Profile)
{
    switch (Profile)
    {
    case ESurvivalLootProfile::Food: return {Food, 34, 0, 1.0f, 1.6f};
    case ESurvivalLootProfile::Building: return {Building, 42, 0, 1.0f, 2.0f};
    case ESurvivalLootProfile::Medical: return {Medical, 42, 0, 1.0f, 1.8f};
    case ESurvivalLootProfile::Office: return {Office, 32, 0, 1.0f, 1.4f};
    case ESurvivalLootProfile::Vehicle: return {Vehicle, 36, 0, 1.0f, 1.6f};
    case ESurvivalLootProfile::Mailbox: return {Mailbox, 18, 0, .85f, .22f};
    case ESurvivalLootProfile::Security: return {Security, 92, 0, 1.0f, 2.4f};
    case ESurvivalLootProfile::PoliceArmory: return {Police, 200, 120, 1.25f, 2.8f};
    case ESurvivalLootProfile::MilitaryArmory: return {Armory, 60, 120, 1.8f, 3.0f, EItem::Sidearm};
    default: return {General, 34, 0, 1.0f, 1.7f};
    }
}

struct FChoice
{
    FSurvivalLootSlot Slot;
    int32 Value;
    int32 Weight;
    int32 DuplicateGroup;
};

constexpr int32 BudgetLimit = 8192;
constexpr int32 BulkStackBudget = 1000;
constexpr int32 DuplicateLimit = 2;
constexpr int32 DuplicateGroupCount = UE_ARRAY_COUNT(Values) + UE_ARRAY_COUNT(SurvivalGear);

int32 GetDuplicateGroup(const FSurvivalLootSlot& Slot)
{
    if (Slot.GearIndex >= 0 && Slot.GearIndex < UE_ARRAY_COUNT(SurvivalGear))
        return UE_ARRAY_COUNT(Values) + Slot.GearIndex;
    if (Slot.ItemId < UE_ARRAY_COUNT(Values) && SurvivalItemMaxStack(Slot.Item()) == 1)
        return Slot.ItemId;
    return INDEX_NONE;
}

FSurvivalLootSlot MakeStack(EItem Item, int32 Count, int32 Quality, int32 Gear = INDEX_NONE)
{
    FSurvivalLootSlot Stack;
    Stack.ItemId = static_cast<uint8>(Item);
    Stack.Count = Count;
    Stack.Quality = Quality;
    Stack.GearIndex = Gear;
    return Stack;
}

void AddChoice(TArray<FChoice>& Choices, FSurvivalLootSlot Stack, int32 Weight, int32 Budget)
{
    const int32 Value = SurvivalLootBudget::GetUnitValue(Stack) * Stack.Count;
    if (Value > 0 && Value <= Budget) Choices.Add({Stack, Value, Weight, GetDuplicateGroup(Stack)});
}
}

int32 SurvivalLootBudget::GetGameStage(int32 Level, int32 DaysSurvived)
{
    Level = FMath::Clamp(Level, 1, FSurvivalProgression::LevelCap);
    return Level + FMath::Clamp(DaysSurvived, 0, Level);
}

int32 SurvivalLootBudget::GetUnitValue(const FSurvivalLootSlot& Slot)
{
    if (Slot.GearIndex >= 0 && Slot.GearIndex < UE_ARRAY_COUNT(SurvivalGear))
        return SurvivalGear[Slot.GearIndex].LootValue;
    if (Slot.ItemId >= UE_ARRAY_COUNT(Values)) return 0;

    const auto& Value = Values[Slot.ItemId];
    const int32 Quality = FMath::Clamp(Slot.Quality, 1, FSurvivalWeaponAssembly::MaxQuality);
    int32 Price = Value.BaseValue + (Value.QualitySteps > 0 ? (Quality - 1) / Value.QualitySteps : 0);
    for (int32 Mod = 0; Slot.InstalledMods && Mod < WeaponModCount; ++Mod)
        if (Mod != FactoryScope && (Slot.InstalledMods & (1ull << Mod)))
            Price += Values[static_cast<int32>(AttachmentItem(Mod))].BaseValue;
    return Price;
}

TArray<FSurvivalLootSlot> SurvivalLootBudget::Roll(ESurvivalLootProfile Profile, int32 GameStage,
    int32 MinimumValue, float DifficultyMultiplier, int32 Capacity, FRandomStream& Random,
    TConstArrayView<FSurvivalLootSlot> AuthoredSlots)
{
    TArray<FSurvivalLootSlot> Result;
    if (Capacity <= 0 || Profile == ESurvivalLootProfile::Authored || Profile == ESurvivalLootProfile::Storage ||
        Profile == ESurvivalLootProfile::Dropped) return Result;

    const FProfile Pool = GetProfile(Profile);
    const float Difficulty = Pool.Difficulty * FMath::Clamp(DifficultyMultiplier, .25f, 4.0f);
    const int32 Stage = FMath::Clamp(GameStage, 1, FSurvivalProgression::LevelCap * 2);
    int32 Budget = FMath::Clamp(FMath::Max3(MinimumValue, Pool.MinimumValue,
        FMath::RoundToInt((Pool.BaseValue + (Stage - 1) * Pool.StageRate) * Difficulty)), 1, BudgetLimit);
    int32 Copies[DuplicateGroupCount] = {};
    for (const auto& Slot : AuthoredSlots)
    {
        if (Slot.IsEmpty()) continue;
        Budget = FMath::Max(0, Budget - GetUnitValue(Slot) * Slot.Count);
        const int32 Group = GetDuplicateGroup(Slot);
        if (Group != INDEX_NONE) Copies[Group] += Slot.Count;
    }
    if (Budget == 0) return Result;
    const int32 QualityCeiling = FMath::Clamp(1 + FMath::RoundToInt((Stage - 1) * 4.0f * Difficulty
        + FMath::Max(0.0f, Difficulty - 1.0f) * 125.0f), 1, FSurvivalWeaponAssembly::MaxQuality);

    if (Pool.GuaranteedItem != EItem::None && Copies[static_cast<int32>(Pool.GuaranteedItem)] == 0
        && Budget >= Values[static_cast<int32>(Pool.GuaranteedItem)].BaseValue)
    {
        auto Stack = MakeStack(Pool.GuaranteedItem, 1, 1);
        const auto& Price = Values[Stack.ItemId];
        const int32 AffordableQuality = 1 + FMath::Max(0, Budget - Price.BaseValue - 12) * Price.QualitySteps;
        const int32 Top = FMath::Min(QualityCeiling, AffordableQuality);
        Stack.Quality = Random.RandRange(FMath::Max(1, Top / 3), Top);
        Result.Add(Stack);
        ++Copies[Stack.ItemId];
        Budget -= GetUnitValue(Stack);
    }

    TArray<FChoice> Choices;
    for (const auto& Entry : Pool.Entries)
    {
        if (Entry.Item == EItem::None)
        {
            // Sample gear options so a long clothing catalog does not dilute the other weights.
            for (int32 Option = 0; Option < 3; ++Option)
                AddChoice(Choices, MakeStack(EItem::None, 1, Random.RandRange(1,QualityCeiling), Random.RandRange(0, UE_ARRAY_COUNT(SurvivalGear) - 1)),
                    FMath::Max(1, Entry.Weight / 3), Budget);
        }
        else if (Values[static_cast<int32>(Entry.Item)].QualitySteps > 0)
        {
            AddChoice(Choices, MakeStack(Entry.Item, 1, 1), FMath::Max(1, Entry.Weight / 4), Budget);
            if (QualityCeiling > 1)
            {
                const int32 Mid = FMath::Max(2, QualityCeiling / 2);
                AddChoice(Choices, MakeStack(Entry.Item, 1, Random.RandRange(2, Mid)), Entry.Weight, Budget);
                AddChoice(Choices, MakeStack(Entry.Item, 1, Random.RandRange(Mid, QualityCeiling)), Entry.Weight, Budget);
            }
        }
        else
        {
            const int32 MaxCount = SurvivalItemMaxStack(Entry.Item);
            const int32 Count = FMath::Min(Entry.MaxCount + (Stage - 1) / 4, MaxCount);
            // A singleton fills small gaps. Two larger stack sizes help higher-stage rolls fit the grid.
            AddChoice(Choices, MakeStack(Entry.Item, 1, 0), Count > 1 ? FMath::Max(1, Entry.Weight / 4) : Entry.Weight, Budget);
            if (Count > 1)
                AddChoice(Choices, MakeStack(Entry.Item, 1 + Count / 2, 0), Entry.Weight, Budget);
            if (Count > 2)
                AddChoice(Choices, MakeStack(Entry.Item, Count, 0), Entry.Weight, Budget);
            if (Budget >= BulkStackBudget && Count < MaxCount)
                AddChoice(Choices, MakeStack(Entry.Item, MaxCount, 0), FMath::Max(1, Entry.Weight / 4), Budget);
        }
    }

    if (Profile == ESurvivalLootProfile::MilitaryArmory || Profile == ESurvivalLootProfile::PoliceArmory)
    {
        for (int32 Mod = 0; Mod < BowBinding; ++Mod)
        {
            if (Profile == ESurvivalLootProfile::PoliceArmory && !FirearmAccepts(0, Mod)) continue;
            AddChoice(Choices, MakeStack(AttachmentItem(Mod), 1, 0), 2, Budget);
        }
    }

    TArray<int32> SlotsNeeded;
    const auto RecalculateValues = [&]
    {
        // A group reaching its limit retires every quality of that item at once.
        Choices.RemoveAll([&](const FChoice& Choice)
        {
            return Choice.DuplicateGroup != INDEX_NONE && Copies[Choice.DuplicateGroup] >= DuplicateLimit;
        });
        const int32 RemainingSlots = Capacity - Result.Num();
        SlotsNeeded.Init(RemainingSlots + 1, Budget + 1);
        SlotsNeeded[0] = 0;
        for (int32 Value = 1; Value <= Budget; ++Value)
            for (const auto& Choice : Choices)
                if (Choice.Value <= Value)
                    SlotsNeeded[Value] = FMath::Min(SlotsNeeded[Value], 1 + SlotsNeeded[Value - Choice.Value]);
        while (Budget > 0 && SlotsNeeded[Budget] > RemainingSlots) --Budget;
    };
    RecalculateValues();

    TArray<int32, TInlineAllocator<64>> Weights;
    Weights.Reserve(Choices.Num());
    while (Budget > 0 && Result.Num() < Capacity)
    {
        const int32 RemainingSlots = Capacity - Result.Num() - 1;
        Weights.Reset();
        int32 Weight = 0;
        for (const auto& Choice : Choices)
        {
            int32 Adjusted = 0;
            if (Choice.Value <= Budget && SlotsNeeded[Budget - Choice.Value] <= RemainingSlots)
            {
                const bool bDuplicate = Choice.DuplicateGroup != INDEX_NONE && Copies[Choice.DuplicateGroup] > 0;
                Adjusted = bDuplicate ? Choice.Weight : 8 * Choice.Weight;
            }
            Weights.Add(Adjusted);
            Weight += Adjusted;
        }
        if (Weight == 0) break;

        int32 Pick = Random.RandRange(1, Weight);
        int32 Group = INDEX_NONE;
        for (int32 Index = 0; Index < Choices.Num(); ++Index)
        {
            Pick -= Weights[Index];
            if (Pick > 0) continue;
            const FChoice& Choice = Choices[Index];
            Result.Add(Choice.Slot);
            Budget -= Choice.Value;
            Group = Choice.DuplicateGroup;
            break;
        }
        if (Group != INDEX_NONE && ++Copies[Group] == DuplicateLimit && Budget > 0 && Result.Num() < Capacity)
            RecalculateValues();
    }
    for (auto& Slot : Result)
    {
        if (!IsWeaponItem(Slot.Item())) continue;
        TArray<int32, TInlineAllocator<10>> Candidates;
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Arsenal); ++Index)
            if (Arsenal[Index].Family == Slot.Item()) Candidates.Add(Index);
        Slot.Firearm = Candidates[Random.RandRange(0, Candidates.Num() - 1)];
    }
    // A loose accessory can arrive fitted. Its price was already charged during the roll.
    for (auto& Weapon : Result)
    {
        if (Weapon.Firearm == INDEX_NONE) continue;
        if (Weapon.Firearm == 1) Weapon.InstalledMods = 1ull << FactoryScope;
        for (auto& Accessory : Result)
        {
            if (!IsAttachmentItem(Accessory.Item()) || Accessory.IsEmpty()) continue;
            const int32 Mod = AttachmentIndex(Accessory.Item());
            if (!FirearmAccepts(Weapon.Firearm, Mod) || Weapon.Quality < RequiredMountQuality(Weapon.Item(), static_cast<int32>(WeaponMods[Mod].Slot))) continue;
            bool Occupied = false;
            for (int32 Installed = 0; Installed < WeaponModCount; ++Installed)
                if ((Weapon.InstalledMods & (1ull << Installed)) && WeaponMods[Installed].Slot == WeaponMods[Mod].Slot) Occupied = true;
            if (!Occupied && Random.FRand() < .5f)
            {
                Weapon.InstalledMods |= 1ull << Mod;
                Accessory.Count = 0;
            }
        }
    }
    Result.RemoveAll([](const auto& Slot){ return Slot.IsEmpty(); });
    return Result;
}
