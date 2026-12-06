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
inline float Damage(Family family,Load load,Zone zone,int armor,float base)
{
    constexpr float force[]={1.f,1.16f,.98f,1.12f,1.55f,1.12f};
    const bool piercing=load==Load::AP || load==Load::API || load==Load::APIHE;
    const float protection=std::clamp(armor*(piercing ? .13f : load==Load::HP ? .39f : .29f),0.f,.85f);
    const float payload=load==Load::HP ? 1.28f : piercing ? .94f : load==Load::Buckshot ? .25f : load==Load::Incendiary ? .76f : 1.f;
    return base*force[int(family)]*payload*(1.f-protection)*(zone==Zone::Head ? 1.45f : zone==Zone::Limb ? .78f : 1.f);
}
inline bool Burns(Load load){return load==Load::Incendiary || load==Load::API || load==Load::APIHE;}
}
