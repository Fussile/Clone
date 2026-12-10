#pragma once

#include "SurvivalVitals.h"

inline bool ReplicateFieldSelection(ESurvivalItem Item)
{
    using I = ESurvivalItem;
    return IsModernTool(Item) || Item==I::Knife || Item==I::StoneAxe || Item==I::SiphonKit ||
        Item==I::SolarKit || Item==I::GeneratorKit;
}

struct FSurvivalTool
{
    const TCHAR* Mesh;
    float Damage;
    double Interval;
    int32 Timber;
    FRotator Stroke;
};

inline const FSurvivalTool& FieldTool(ESurvivalItem Item)
{
    static const FSurvivalTool Tools[] = {
        {TEXT("Pick"), 34, .92, 0, FRotator(76, 0, -7)},
        {TEXT("Hatchet"), 27, .55, 6, FRotator(37, -29, 12)},
        {TEXT("FireAxe"), 48, 1.05, 9, FRotator(65, -32, 16)},
        {TEXT("Shovel"), 26, .78, 0, FRotator(48, 12, -18)},
        {TEXT("Chainsaw"), 22, .16, 3, FRotator(2, 1, 2)}
    };
    return Tools[static_cast<int32>(Item) - static_cast<int32>(ESurvivalItem::Pick)];
}
