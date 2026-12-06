#pragma once
#include <algorithm>
#include <cmath>

namespace SurvivalThreat
{
// Points buy members and equipment. Profiles are in Walker, Runner, Hound, Toxic order.
struct Profile { int cost,health,speed,strike; };
inline constexpr Profile Profiles[]={{4,90,235,15},{6,55,430,15},{5,45,510,10},{12,120,185,20}};
inline int PlayerValue(int level,int earnedRanks,double gear)
{
    return std::clamp(8+2*std::max(0,level-1)+earnedRanks/2+
        int(5*std::log2(1.+std::max(0.,gear)/300.)),8,160);
}
struct Member
{
    int kind=0,armor=0;
    int cost() const {return Profiles[kind].cost+((armor&1)?2:0)+((armor&2)?4:0);}
};
template<class Random>
Member Choose(int remaining,int preferred,Random roll)
{
    Member member;
    const float choice=roll();
    const int candidate=choice<.50f ? 0 : choice<.73f ? preferred : choice<.84f ? 1 : choice<.94f ? 2 : 3;
    if (Profiles[candidate].cost<=remaining) member.kind=candidate;
    if (member.kind!=2 && roll()<.28f)
    {
        const int first=roll()<.6f ? 1 : 2;
        member.armor=first;
        if (member.cost()>remaining) member.armor=0;
        else if (roll()<.16f)
        {
            member.armor=3;
            if (member.cost()>remaining) member.armor=first;
        }
    }
    return member;
}
}
