#pragma once

#include <cmath>

namespace SurvivalWheelDirection
{
inline constexpr double Turn = 6.2831853071795864769;

struct Point { double X, Y; };

inline Point Icon(int Index, int Count)
{
    const double Angle = Turn * Index / Count;
    return {std::sin(Angle), -std::cos(Angle)};
}

// Screen coordinates, with twelve o'clock as slot zero and clockwise ordering.
inline int Nearest(Point Offset, int Count)
{
    if (Count <= 0 || std::hypot(Offset.X, Offset.Y) < 8.) return -1;
    const double Angle = std::atan2(Offset.X, -Offset.Y);
    return (int(std::floor(Angle * Count / Turn + .5)) + Count) % Count;
}

inline Point Move(Point Offset, Point Delta)
{
    Offset.X += Delta.X;
    Offset.Y += Delta.Y;
    const double Radius = std::hypot(Offset.X, Offset.Y);
    if (Radius > 32.) return {32. * Offset.X / Radius, 32. * Offset.Y / Radius};
    return Offset;
}
}
