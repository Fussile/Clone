#pragma once
#include <algorithm>
namespace SurvivalImpact
{
// Abstract inventory families and damage scores shared by all NPC impacts.
enum class Family { Pistol, Magnum, Carbine, HeavyRifle, Massive, Shotgun };
enum class Load { FMJ, HP, AP, API, APIHE, Slug, Buckshot, Incendiary };
enum class Zone { Head, Torso, Limb };
inline Zone Region(double height,double lateral)
{
    if (height>.65) return Zone::Head;
    return height<-.25 || lateral>.8 ? Zone::Limb : Zone::Torso;
}
// Fictional HP values before hit location and armor. Quality and training add
// bounded bonuses so a well-made starter gun stays in its cartridge family.
inline float ShotBase(Family family, int quality, float skill, float technique, float temporary)
{
    constexpr float points[] = {28.f, 38.f, 42.f, 62.f, 100.f, 54.f};
    const float condition = (std::clamp(quality, 1, 999) - 1) / 998.f;
    const float training = std::clamp(.35f*(skill-1.f) + .35f*(technique-1.f) + (temporary-1.f), 0.f, .35f);
    return points[int(family)] * (1.f + .25f*condition + training);
}
inline float Damage(Load load,Zone zone,int armor,float base)
{
    const bool piercing=load==Load::AP || load==Load::API || load==Load::APIHE;
    const float protection=std::clamp(armor*(piercing ? .13f : load==Load::HP ? .39f : .29f),0.f,.85f);
    const float payload=load==Load::HP ? 1.28f : piercing ? .94f : load==Load::Buckshot ? .19f : load==Load::Incendiary ? .76f : 1.f;
    return base*payload*(1.f-protection)*(zone==Zone::Head ? 1.45f : zone==Zone::Limb ? .78f : 1.f);
}
inline bool Burns(Load load){return load==Load::Incendiary || load==Load::API || load==Load::APIHE;}
}
