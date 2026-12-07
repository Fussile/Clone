#pragma once
#include "SurvivalVitals.h"
#include "SurvivalAmmo.h"

struct FSurvivalFirearm
{
    ESurvivalItem Family;
    const TCHAR* Asset;
    const TCHAR* Label;
    int32 Capacity;
    float AutomaticInterval = 0.f;
};

inline constexpr FSurvivalFirearm Arsenal[] = {
    {ESurvivalItem::Sidearm, TEXT(""), TEXT("Sidearm"), 12},
    {ESurvivalItem::Rifle, TEXT(""), TEXT("Sniper rifle"), 4},
    {ESurvivalItem::Sidearm, TEXT("Makarov"), TEXT("Makarov PM"), 8},
    {ESurvivalItem::Sidearm, TEXT("Python357"), TEXT(".357 Python"), 6},
    {ESurvivalItem::Rifle, TEXT("ScrapRifle"), TEXT("Scrap rifle"), 4},
    {ESurvivalItem::Rifle, TEXT("AK12"), TEXT("AK-12"), 30, .12f},
    {ESurvivalItem::Rifle, TEXT("HK416"), TEXT("HK416 A7"), 30, .11f},
    {ESurvivalItem::Rifle, TEXT("MP7"), TEXT("MP7A1"), 20, .085f},
    {ESurvivalItem::Rifle, TEXT("Scorpion"), TEXT("Scorpion EVO 3"), 30, .095f},
    {ESurvivalItem::PrimitiveBow, TEXT("PrimitiveBow"), TEXT("Primitive bow"), 0},
    {ESurvivalItem::WoodenBow, TEXT("WoodenBow"), TEXT("Wooden bow"), 0},
    {ESurvivalItem::CompoundBow, TEXT("CompoundBow"), TEXT("Compound bow"), 0},
    {ESurvivalItem::Crossbow, TEXT("Crossbow"), TEXT("Crossbow"), 0},
    {ESurvivalItem::Knife, TEXT("Knife"), TEXT("Hunting knife"), 0},
    {ESurvivalItem::Sidearm, TEXT("DesertEagle"), TEXT("Desert Eagle .50 AE"), 7},
    {ESurvivalItem::Rifle, TEXT("PumpShotgun"), TEXT("Pump shotgun"), 5},
};

inline constexpr int32 PythonModel = 3;
inline constexpr int32 DesertEagleModel = 14;
inline constexpr int32 PumpShotgunModel = 15;

inline constexpr ESurvivalItem FirearmAmmo(ESurvivalItem Family, int32 Model)
{
    if (Model==7 || Model==8) return ESurvivalItem::Rounds;
    if (Model==4 || Model==5 || Model==6) return ESurvivalItem::CarbineFMJ;
    if (Model == DesertEagleModel) return ESurvivalItem::MagnumRounds;
    if (Model == PumpShotgunModel) return ESurvivalItem::Shells;
    return Family == ESurvivalItem::Sidearm ? ESurvivalItem::Rounds : ESurvivalItem::RifleRounds;
}

inline int32 FirearmIndex(ESurvivalItem Family, int32 Index)
{
    if (Index >= 0 && Index < UE_ARRAY_COUNT(Arsenal) && Arsenal[Index].Family == Family) return Index;
    for (int32 Candidate = 0; Candidate < UE_ARRAY_COUNT(Arsenal); ++Candidate)
        if (Arsenal[Candidate].Family == Family) return Candidate;
    return INDEX_NONE;
}
