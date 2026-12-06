#pragma once

#include <algorithm>
#include <array>
#include <cmath>

// Simulation units and probabilities below are game balance values.
namespace SurvivalInjury
{
enum class Source { Zombie, Blunt, Sharp, Arrow, Handgun, Rifle };
enum class Zone { Head, Chest, Abdomen, Arm, Leg };
enum class Protection { None, Fabric, Impact, Soft, Plate };
enum class Condition { Sprain, Fracture, Infection, Contusion, Bleeding, Cut, Concussion, InternalBleed, Shock, Lung, Hypoxia, Hypotension, ArmFracture, Count };
enum class Care { Bandage, Dressing, Splint, Cast, Antibiotics, TraumaKit };
constexpr int Count = static_cast<int>(Condition::Count);
constexpr int MaxHealth = 100;
inline int FallDamage(double dropCm)
{
    if (dropCm <= 300.) return 0;
    return std::clamp(static_cast<int>(std::ceil((dropCm-300.) / 9.)),1,MaxHealth);
}
inline double FallRisk(int damage)
{
    return std::clamp((damage-1.)/(MaxHealth-1.),0.,1.);
}
enum class Site { Head, Chest, Abdomen, LeftArm, RightArm, LeftLeg, RightLeg, Count };
constexpr int SiteCount=static_cast<int>(Site::Count);
inline Site hitSite(Zone zone,bool right)
{
    if (zone==Zone::Arm) return right ? Site::RightArm : Site::LeftArm;
    if (zone==Zone::Leg) return right ? Site::RightLeg : Site::LeftLeg;
    return static_cast<Site>(zone);
}
struct State
{
    std::array<float,Count> seconds{};
    std::array<std::array<float,Count>,SiteCount> wounds{};
    void wound(Condition c,float duration,Site site)
    {
        give(c,duration);
        if (has(c) && c!=Condition::Shock && c!=Condition::Infection)
        {
            auto& timer=wounds[int(site)][int(c)];
            timer=std::max(timer,duration);
        }
    }
    int support = 0;
    int armSupport = 0;
    float blood = 100.f, lungDelay = 0.f, strain = 0.f, damageDebt = 0.f;

    float& time(Condition c) { return seconds[static_cast<int>(c)]; }
    bool has(Condition c) const { return seconds[static_cast<int>(c)] > 0; }
    void give(Condition c, float duration)
    {
        if (c==Condition::Sprain && has(Condition::Fracture)) return;
        if (c==Condition::Fracture)
        {
            time(Condition::Sprain)=0;
            for (auto& site:wounds) site[int(Condition::Sprain)]=0;
            support=0;
        }
        time(c)=std::max(time(c),duration);
    }
    void land(int damage, double injuryRoll, double breakRoll,bool right=false)
    {
        const double risk=FallRisk(damage);
        if (damage>=MaxHealth || injuryRoll>=risk) return;
        const auto site=hitSite(Zone::Leg,right);
        if (breakRoll<risk) wound(Condition::Fracture,720,site);
        else wound(Condition::Sprain,300,site);
    }
    float speed() const
    {
        float factor=has(Condition::Fracture) ? .40f+.15f*support : has(Condition::Sprain) ? .75f+.08f*support : 1.f;
        if (has(Condition::Shock)||has(Condition::Hypotension)||has(Condition::Concussion)) factor*=.8f;
        return factor;
    }
    bool treat(Care care)
    {
        using C=Condition;
        if (care==Care::Splint || care==Care::Cast)
        {
            int level=care==Care::Cast ? 2 : 1;
            bool leg=(has(C::Sprain)||has(C::Fracture)) && support<level;
            bool arm=has(C::ArmFracture) && armSupport<level;
            if (!leg && !arm) return false;
            if (leg) support=level;
            if (arm) armSupport=level;
            strain=0;
            return true;
        }
        bool changed=false;
        auto clear=[&](C c){ if (has(c)) { time(c)=0; for (auto& site:wounds) site[int(c)]=0; changed=true; } };
        if (care==Care::Antibiotics) clear(C::Infection);
        if (care==Care::Bandage || care==Care::Dressing || care==Care::TraumaKit) clear(C::Bleeding);
        if (care==Care::Dressing || care==Care::TraumaKit) { clear(C::Cut); clear(C::Contusion); }
        if (care==Care::TraumaKit)
        {
            for (C c : {C::InternalBleed,C::Lung,C::Shock,C::Hypoxia,C::Hypotension,C::Concussion}) clear(c);
            if (blood<100) changed=true;
            blood=100; lungDelay=0;
        }
        return changed;
    }
    template<class Roll>
    int strike(Source weapon, Zone zone, Protection armor, int damage, float threat, Roll roll,bool right=false,float bluntRisk=1.f)
    {
        using C=Condition;
        const auto inflict=[&](C c,float duration){wound(c,duration,hitSite(zone,right));};
        bool bullet=weapon==Source::Handgun || weapon==Source::Rifle;
        bool stopped=bullet && (armor==Protection::Plate || (armor==Protection::Soft && weapon==Source::Handgun));
        float exposure=1.f;
        if (stopped) exposure=.12f;
        else if (!bullet && armor!=Protection::None) exposure=armor==Protection::Fabric ? .94f : .58f;
        auto chance=[&](float p){return roll()<std::clamp(p*exposure*(weapon==Source::Blunt ? bluntRisk : 1.f),0.f,1.f);};
        if (weapon==Source::Zombie)
        {
            if (chance(.13f*threat)) inflict(C::Bleeding,90);
            if (chance(.08f*threat)) inflict(C::Infection,720);
            if (chance(.22f*threat)) inflict(C::Contusion,120);
            if ((zone==Zone::Leg || zone==Zone::Arm) && chance(.09f*threat))
                inflict(zone==Zone::Leg ? C::Fracture : C::ArmFracture,720);
        }
        else if (weapon==Source::Blunt || stopped)
        {
            if (chance(.62f) || stopped) inflict(C::Contusion,120);
            if (zone==Zone::Head && chance(.4f)) inflict(C::Concussion,240);
            if ((zone==Zone::Leg || zone==Zone::Arm) && chance(.24f))
                inflict(zone==Zone::Leg ? C::Fracture : C::ArmFracture,720);
        }
        else
        {
            if (chance(bullet ? .97f : .80f)) inflict(C::Bleeding,120);
            if (chance(.48f)) inflict(C::Cut,210);
            if ((zone==Zone::Chest || zone==Zone::Abdomen) && chance(.25f)) inflict(C::InternalBleed,240);
            if (bullet && chance(.20f)) inflict(C::Shock,100);
            if (bullet && zone==Zone::Chest && chance(.30f)) inflict(C::Lung,180);
        }
        return std::max(1,static_cast<int>(std::round(damage*(stopped ? .30f : exposure)*(zone==Zone::Head ? 1.2f : 1.f))));
    }
    template<class Roll>
    int advance(float dt,bool walking,bool sprinting,Roll roll,bool pressureSupport=false,bool concussionCare=false,bool shockCare=false)
    {
        using C=Condition;
        if (has(C::Lung)) { lungDelay+=dt; if (lungDelay>=12) give(C::Hypoxia,30); } else lungDelay=0;
        float loss=(has(C::Bleeding) ? .30f : 0.f)+(has(C::InternalBleed) ? .42f : 0.f);
        blood=std::clamp(blood+(loss>0 ? -loss : .10f)*dt,0.f,100.f);
        if (pressureSupport) time(C::Hypotension)=0;
        else if (blood<65) give(C::Hypotension,3);
        damageDebt+=dt*((has(C::Hypoxia) ? .6f : 0.f)+(has(C::Infection) ? .07f : 0.f)+(blood<45 ? .7f : 0.f));
        bool stressed=(has(C::Sprain) && sprinting) || (has(C::Fracture) && walking);
        if (stressed && support<2)
        {
            strain+=dt;
            while (strain>=8)
            {
                strain-=8;
                if (roll()<(support==1 ? .04 : .16))
                {
                    if (has(C::Sprain))
                    {
                        const auto side=wounds[int(Site::RightLeg)][int(C::Sprain)]>0 ? Site::RightLeg : Site::LeftLeg;
                        wound(C::Fracture,720,side);
                    }
                    else { time(C::Fracture)=std::min(900.f,time(C::Fracture)+15.f); damageDebt+=1; }
                }
            }
        }
        for (int i=0;i<Count;++i)
        {
            bool leg=i==int(C::Sprain)||i==int(C::Fracture);
            float rate=leg ? 1.f+.6f*support : 1.f;
            if (i==int(C::ArmFracture)) rate=1.f+.6f*armSupport;
            if (concussionCare && i==int(C::Concussion)) rate=3.f;
            if (shockCare && i==int(C::Shock)) rate=2.f;
            if (leg && sprinting) rate=0;
            seconds[i]=std::max(0.f,seconds[i]-dt*rate);
            for (auto& site:wounds) site[i]=std::min(seconds[i],std::max(0.f,site[i]-dt*rate));
        }
        if (!has(C::Sprain)&&!has(C::Fracture)) {support=0; strain=0;}
        if (!has(C::ArmFracture)) armSupport=0;
        int damage=static_cast<int>(damageDebt);
        damageDebt-=damage;
        return damage;
    }
};
}
