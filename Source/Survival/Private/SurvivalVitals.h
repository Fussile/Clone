#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "SurvivalProgression.h"
#include "SurvivalVitals.generated.h"

enum class ESurvivalItem : uint8
{
    Sidearm, Food, Water, Bandage, Timber, Stone, Cloth, Rounds, TimberDoor, Rifle, RifleRounds, BuilderGuide, ScavengerNotes, DressingSchematic, FieldDressing,
    RifleStock, RifleReceiver, RifleBarrel, RifleMagazine, SidearmGrip, SidearmFrame, SidearmBarrel, SidearmSlide,
    GripWrap, BarrelWeight, IRSight, VariableScope, GreenLaser, RedLaser, IRLaser, Bipod,
    Suppressor, MuzzleBrake, ExtendedMagazine, QuickMagazine, Sling, FasterBolt, Flashlight, IRIlluminator,
    LightStock, CloseQuartersStock, HeavyStock, ThermalSight, FactoryScope, ReflexSight, BurstTrigger, AutoTrigger, None,
    BowBinding, BowSight, KnifeWrap, KnifeBalance,
    PrimitiveBow, WoodenBow, CompoundBow, Crossbow, Knife, Arrows, Bolts, WoodenStave, WoodenString,
    CompoundRiser, CompoundLimbs, CompoundCams, CrossbowStock, CrossbowProd, CrossbowString, CrossbowLatch,
    IronOre, CopperOre, ScrapIron, TinScrap, IronIngot, CopperIngot, BronzeIngot, MachineSpring, Gear,
    SalvageTools, FieldCrucible, FilterPump, EmptyBottle, RawWater,
    StrainedWater, PlantFiber, Plastic, Steel, Hammer, StoneAxe,
    StoneSpear, Bedroll, FiberShirt, FiberPants, ChemSet, MachineBench,
    Forge, Campfire, Stove, Printer, Catalyst, Decanter,
    Chamber, Lathe, Sawmill, Mill, Bellows, Mold,
    Pot, Grill, Oven, PowerSupply, Filament, ToughFilament,
    FuelCell, GrilledMeal, OvenMeal, ToolManual, ScienceManual, SteelManual, PannierRack, TouringGears, ScooterBasket, RegenBrake, RailReflex, HoloSight,
    Pick, Hatchet, FireAxe, Shovel, Chainsaw, Fasteners, CopperWire, BindingTape, MagnumRounds, Shells, Foregrip, ExtendedTube, PumpActionKit, Benzine, PedalAssist, ElectricDrive, Splint, Cast, Antibiotics, TraumaKit, Epinephrine, Amphetamines, Vicodin, EnergyDrink, Cigarettes, Beer, PistolHP, PistolAP, MagnumHP, MagnumAP, CarbineFMJ, CarbineHP, CarbineAP, HeavyRifleHP, HeavyRifleAP, MassiveFMJ, MassiveAP, MassiveAPI, MassiveAPIHE, ShotgunBuckshot, ShotgunIncendiary,
    Bed, Chair, Table, ClaimBlock, SmallBox, StorageCrate, Locker, WorkLamp, BaseBattery, SolarKit, GeneratorKit, RawMeat, AnimalFat, Bone, Hide, Fur, Antler, Feathers, Snakeskin, InfectedTissue, RoastGame, GameStew, SiphonKit, RawBenzine, Count
};

constexpr float SurvivalWaterIllnessChance(ESurvivalItem Water)
{
    return Water == ESurvivalItem::RawWater ? .80f : Water == ESurvivalItem::StrainedWater ? .65f : 0.f;
}

constexpr bool IsModernTool(ESurvivalItem Item)
{
    return Item >= ESurvivalItem::Pick && Item <= ESurvivalItem::Chainsaw;
}

constexpr bool IsWorkshopItem(ESurvivalItem Item)
{
    return (Item >= ESurvivalItem::IronOre && Item <= ESurvivalItem::RegenBrake) || (Item >= ESurvivalItem::Pick && Item <= ESurvivalItem::Shells)
        || (Item >= ESurvivalItem::Benzine && Item < ESurvivalItem::Count);
}

inline constexpr bool IsPharmaceuticalOrRecreational(ESurvivalItem Item)
{
    return Item>=ESurvivalItem::Epinephrine && Item<=ESurvivalItem::Beer;
}

constexpr int32 WorkshopIndex(ESurvivalItem Item)
{
    // The optics between the two ranges use separate attachment storage.
    const int32 LegacyCount = static_cast<int32>(ESurvivalItem::RegenBrake) - static_cast<int32>(ESurvivalItem::IronOre) + 1;
    if (Item >= ESurvivalItem::Benzine) return LegacyCount + static_cast<int32>(ESurvivalItem::Shells)-static_cast<int32>(ESurvivalItem::Pick)+1
        +static_cast<int32>(Item)-static_cast<int32>(ESurvivalItem::Benzine);
    return Item >= ESurvivalItem::Pick ? LegacyCount + static_cast<int32>(Item) - static_cast<int32>(ESurvivalItem::Pick)
                              : static_cast<int32>(Item) - static_cast<int32>(ESurvivalItem::IronOre);
}

inline constexpr bool IsAttachmentItem(ESurvivalItem Item)
{
    return (Item >= ESurvivalItem::Foregrip && Item <= ESurvivalItem::PumpActionKit) || Item == ESurvivalItem::RailReflex || Item == ESurvivalItem::HoloSight
        || (Item >= ESurvivalItem::GripWrap && Item <= ESurvivalItem::AutoTrigger)
        || (Item >= ESurvivalItem::BowBinding && Item <= ESurvivalItem::KnifeBalance);
}

inline constexpr bool IsFieldWeapon(ESurvivalItem Item)
{
    return Item >= ESurvivalItem::PrimitiveBow && Item <= ESurvivalItem::Knife;
}

inline constexpr bool IsWeaponItem(ESurvivalItem Item)
{
    return IsFieldWeapon(Item) || Item == ESurvivalItem::Sidearm || Item == ESurvivalItem::Rifle;
}

const TCHAR* SurvivalItemName(ESurvivalItem Item);

struct FSurvivalWeaponAssembly
{
    static constexpr int32 PartCount = 4;
    static constexpr int32 FactoryQuality = 40;
    static constexpr int32 MaxQuality = 999;
    static constexpr int32 SlotsFor(ESurvivalItem Weapon)
    {
        switch (Weapon)
        {
        case ESurvivalItem::Sidearm: case ESurvivalItem::Rifle: case ESurvivalItem::Crossbow: return 4;
        case ESurvivalItem::CompoundBow: return 3;
        case ESurvivalItem::WoodenBow: return 2;
        default: return 0;
        }
    }
    void Initialize(ESurvivalItem Weapon, int32 Quality);
    static constexpr ESurvivalItem FirstPart(ESurvivalItem Weapon)
    {
        switch (Weapon)
        {
        case ESurvivalItem::Rifle: return ESurvivalItem::RifleStock;
        case ESurvivalItem::Sidearm: return ESurvivalItem::SidearmGrip;
        case ESurvivalItem::WoodenBow: return ESurvivalItem::WoodenStave;
        case ESurvivalItem::CompoundBow: return ESurvivalItem::CompoundRiser;
        case ESurvivalItem::Crossbow: return ESurvivalItem::CrossbowStock;
        default: return ESurvivalItem::None;
        }
    }

    static constexpr int32 PartIndex(ESurvivalItem Item, ESurvivalItem Weapon = ESurvivalItem::Rifle)
    {
        const int32 Slot = static_cast<int32>(Item) - static_cast<int32>(FirstPart(Weapon));
        return Slot >= 0 && Slot < SlotsFor(Weapon) ? Slot : INDEX_NONE;
    }

    static const TCHAR* PartName(int32 Slot, ESurvivalItem Weapon = ESurvivalItem::Rifle);
    static int32 SpareQuality(int32 Slot);
    int32 GetPartQuality(int32 Slot) const { return Parts[Slot]; }
    bool IsComplete() const;
    int32 GetQuality() const;
    // Installs a part of the given quality and returns the quality of the part it replaced.
    int32 SwapPart(int32 Slot, int32 NewQuality);

private:
    int32 ActiveSlots = PartCount;
    int32 BodyQuality = FactoryQuality;
    int32 Parts[PartCount] = {FactoryQuality, FactoryQuality, FactoryQuality, FactoryQuality};
};
static_assert(FSurvivalWeaponAssembly::PartIndex(ESurvivalItem::RifleMagazine) == FSurvivalWeaponAssembly::PartCount - 1);

USTRUCT()
struct FStoredGenerator
{
    GENERATED_BODY()
    UPROPERTY() float Fuel = 0.f;
    UPROPERTY() float Raw = 0.f;
    UPROPERTY() float Condition = 100.f;
};

// One backpack cell. Plain items stack up to SurvivalItemMaxStack. Parts carry their own quality and never stack.
struct FSurvivalPackCell
{
    ESurvivalItem Item = ESurvivalItem::None;
    int32 Count = 0;
    int32 Quality = 0;

    int32 GearIndex = INDEX_NONE;
    int32 WeaponId = INDEX_NONE;
    int32 Dye=0;
    FStoredGenerator Generator;

    bool IsEmpty() const { return (Item == ESurvivalItem::None && GearIndex == INDEX_NONE) || Count <= 0; }
};

int32 SurvivalItemMaxStack(ESurvivalItem Item);
inline bool SurvivalItemHasQuality(ESurvivalItem Item)
{
    return (Item >= ESurvivalItem::RifleStock && Item <= ESurvivalItem::SidearmSlide)
        || (Item >= ESurvivalItem::WoodenStave && Item <= ESurvivalItem::CrossbowLatch);
}

struct FSurvivalIngredient
{
    ESurvivalItem Item;
    int32 Count;
};

struct FSurvivalRecipe
{
    ESurvivalItem Output;
    const TCHAR* Category;
    const TCHAR* Description;
    TArray<FSurvivalIngredient> Ingredients;
    ETraining RequiredTraining = ETraining::Count;
    ESurvivalItem RequiredTool = ESurvivalItem::None;
    ESurvivalItem Station = ESurvivalItem::None;
    ESurvivalItem Module = ESurvivalItem::None;
};

TConstArrayView<FSurvivalRecipe> GetSurvivalRecipes();

USTRUCT()
struct FSurvivalItems
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Food = 0;
    UPROPERTY()
    int32 Water = 0;
    UPROPERTY()
    int32 Cloth = 0;
    UPROPERTY()
    int32 Bandages = 0;
    UPROPERTY()
    int32 Rounds = 0;

    UPROPERTY()
    int32 TimberDoors = 0;
    UPROPERTY()
    int32 RifleRounds = 0;
    UPROPERTY()
    int32 Arrows = 0;
    UPROPERTY()
    int32 Bolts = 0;
    UPROPERTY()
    int32 BuilderGuides = 0;
    UPROPERTY()
    int32 ScavengerNotes = 0;
    UPROPERTY()
    int32 DressingSchematics = 0;
    UPROPERTY()
    int32 FieldDressings = 0;
    UPROPERTY()
    int32 RifleParts[4]{};
    UPROPERTY()
    int32 SidearmParts[4]{};

    static_assert(FSurvivalWeaponAssembly::PartCount == 4);
    UPROPERTY()
    int32 WorkshopStacks[116]{};
    static_assert(WorkshopIndex(ESurvivalItem::RawBenzine) + 1 == UE_ARRAY_COUNT(WorkshopStacks));
    void Add(const FSurvivalItems& Other);
};

struct FSurvivalVitals
{
    static constexpr float Max = 100.0f;

    float Hunger = Max;
    float Thirst = Max;
    float Stamina = Max;

    bool CanSprint() const { return !bExhausted; }
    int32 Advance(float DeltaSeconds, bool bSprinting, float MovementEffort, float AmbientCelsius, float SprintCost, float StaminaRecovery, float HungerDrain, float ThirstDrain);

private:
    float DeprivationTime = 0.0f;
    bool bExhausted = false;
};
