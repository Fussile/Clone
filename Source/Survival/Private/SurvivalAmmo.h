#pragma once
#include "SurvivalVitals.h"
#include "SurvivalImpact.h"

struct FAmmoLoad
{
    ESurvivalItem Item;
    SurvivalImpact::Family Family;
    SurvivalImpact::Load Load;
};
inline constexpr FAmmoLoad AmmoLoads[] = {
    {ESurvivalItem::Rounds,SurvivalImpact::Family::Pistol,SurvivalImpact::Load::FMJ},
    {ESurvivalItem::PistolHP,SurvivalImpact::Family::Pistol,SurvivalImpact::Load::HP},
    {ESurvivalItem::PistolAP,SurvivalImpact::Family::Pistol,SurvivalImpact::Load::AP},
    {ESurvivalItem::MagnumRounds,SurvivalImpact::Family::Magnum,SurvivalImpact::Load::FMJ},
    {ESurvivalItem::MagnumHP,SurvivalImpact::Family::Magnum,SurvivalImpact::Load::HP},
    {ESurvivalItem::MagnumAP,SurvivalImpact::Family::Magnum,SurvivalImpact::Load::AP},
    {ESurvivalItem::CarbineFMJ,SurvivalImpact::Family::Carbine,SurvivalImpact::Load::FMJ},
    {ESurvivalItem::CarbineHP,SurvivalImpact::Family::Carbine,SurvivalImpact::Load::HP},
    {ESurvivalItem::CarbineAP,SurvivalImpact::Family::Carbine,SurvivalImpact::Load::AP},
    {ESurvivalItem::RifleRounds,SurvivalImpact::Family::HeavyRifle,SurvivalImpact::Load::FMJ},
    {ESurvivalItem::HeavyRifleHP,SurvivalImpact::Family::HeavyRifle,SurvivalImpact::Load::HP},
    {ESurvivalItem::HeavyRifleAP,SurvivalImpact::Family::HeavyRifle,SurvivalImpact::Load::AP},
    {ESurvivalItem::MassiveFMJ,SurvivalImpact::Family::Massive,SurvivalImpact::Load::FMJ},
    {ESurvivalItem::MassiveAP,SurvivalImpact::Family::Massive,SurvivalImpact::Load::AP},
    {ESurvivalItem::MassiveAPI,SurvivalImpact::Family::Massive,SurvivalImpact::Load::API},
    {ESurvivalItem::MassiveAPIHE,SurvivalImpact::Family::Massive,SurvivalImpact::Load::APIHE},
    {ESurvivalItem::Shells,SurvivalImpact::Family::Shotgun,SurvivalImpact::Load::Slug},
    {ESurvivalItem::ShotgunBuckshot,SurvivalImpact::Family::Shotgun,SurvivalImpact::Load::Buckshot},
    {ESurvivalItem::ShotgunIncendiary,SurvivalImpact::Family::Shotgun,SurvivalImpact::Load::Incendiary},
};
inline const TCHAR* ExampleCartridges(SurvivalImpact::Family Family)
{
    using F = SurvivalImpact::Family;
    switch (Family)
    {
    case F::Pistol: return TEXT("9 mm, .45 ACP, 9×18 mm, .357 Magnum");
    case F::Magnum: return TEXT(".44 Magnum, .50 AE");
    case F::Carbine: return TEXT("5.56 mm, 7.62×39 mm, 5.45 mm");
    case F::HeavyRifle: return TEXT(".308, 7.62×54R, .300 Win Mag, .30-06");
    case F::Massive: return TEXT("12.7 mm, .50 BMG, 20 mm");
    case F::Shotgun: return TEXT("Shotgun shells");
    }
    return TEXT("");
}
inline const FAmmoLoad* FindAmmoLoad(ESurvivalItem Item)
{
    for (const auto& Load : AmmoLoads) if (Load.Item==Item) return &Load;
    return nullptr;
}
