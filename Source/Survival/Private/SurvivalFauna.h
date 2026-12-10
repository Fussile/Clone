#pragma once
#include <algorithm>

namespace SurvivalFauna
{
enum class Species : unsigned char { Pig, Bear, Wolf, Dove, Rooster, Bluebird, Pigeon, Elk, Snake, Zombie, Count };
enum class Harvest : unsigned char { Meat, Fat, Bone, Hide, Fur, Antler, Feathers, Snakeskin, Tissue, Count };

struct Profile
{
    const char* Name;
    const char* Asset;
    int Health, Speed, Strike;
    int Length, Width, Height;
    int Yield[static_cast<int>(Harvest::Count)];
};

inline constexpr Profile Profiles[] = {
    {"Black pig", "Pig",             85, 360,  9, 130, 56,  82, { 6,3,3,2,0,0,0,0,0}},
    {"Bear", "Bear",                240, 430, 18, 210, 96, 140, {14,8,7,4,3,0,0,0,0}},
    {"Wolf", "Wolf",                 40, 410,  5,  96, 33,  65, { 3,1,2,1,2,0,0,0,0}},
    {"Mourning dove", "Dove",        10, 340,  0,  31, 13,  21, { 1,1,1,0,0,0,4,0,0}},
    {"Rooster", "Rooster",           10, 175,  0,  40, 24,  44, { 2,1,1,0,0,0,4,0,0}},
    {"Eastern bluebird", "Bluebird",  9, 320,  0,  19, 9,  12, { 1,1,1,0,0,0,5,0,0}},
    {"Pigeon", "Pigeon",             14, 290,  0,  34, 15,  25, { 3,1,2,0,0,0,6,0,0}},
    {"Elk", "Elk",                  145, 480,  0, 205, 65, 166, {12,4,6,4,0,2,0,0,0}},
    {"Snake", "Snake",               12, 130,  3,  78, 18,  11, { 1,1,1,0,0,0,0,2,0}},
    {"Zombie", "",                    0,   0,  0, 170, 55,  32, { 0,0,3,0,0,0,0,0,4}},
};
static_assert(sizeof(Profiles)/sizeof(Profiles[0]) == static_cast<unsigned>(Species::Count));

constexpr const Profile& Info(Species Kind) { return Profiles[static_cast<unsigned>(Kind)]; }
constexpr int CarcassHealth(Species kind)
{
    return std::clamp(Info(kind).Length / 2, 30, 105);
}
constexpr int Yield(Species Kind, Harvest Product, bool Knife)
{
    const int Full = Info(Kind).Yield[static_cast<unsigned>(Product)];
    if (Knife) return Full;
    if (Full == 1 && Product == Harvest::Meat) return 1;
    return Full / 2;
}
}
