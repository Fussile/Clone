#pragma once

#include <algorithm>
#include <cmath>

namespace VehicleDynamics
{
enum class Kind : unsigned char { Bicycle, Scooter, Dirtbike, Pickup, Helicopter, Quadrotor, Count };
struct Profile
{
    float TopSpeed, Acceleration, Brake, Grip, Wheelbase, SteerDegrees, RollingDrag;
};
// Speeds in cm/s, accelerations in cm/s². The steering angle is at the front axle.
inline constexpr Profile Profiles[] = {
    {790, 230, 480, 600, 108, 34, 10}, {960, 290, 510, 560, 90, 30, 14},
    {1890, 530, 650, 740, 146, 33, 18}, {2150, 345, 560, 640, 285, 34, 14},
    {1950, 325, 0, 0, 0, 54, 0}, {1400, 385, 0, 0, 0, 70, 0}
};
inline bool Aircraft(Kind K) { return K == Kind::Helicopter || K == Kind::Quadrotor; }
inline constexpr double Pi = 3.141592653589793;
struct Motion
{
    double X=0, Y=0, Z=0, Heading=0, Steering=0, Crank=0, YawRate=0;
};
inline double Approach(double From, double To, double Step)
{
    return From + std::clamp(To-From, -Step, Step);
}
struct Controls { double Throttle=0, Turn=0, Lift=0; bool Brake=false; };
inline bool CanFootReverse(Kind K)
{
    return K==Kind::Bicycle || K==Kind::Scooter || K==Kind::Dirtbike;
}
inline void Step(Kind K, Motion& M, const Controls& C, double Dt, double Traction, bool Grounded,
                 bool Powered, bool Assist, double SpeedScale, double SlopeX, double SlopeY)
{
    const auto& P = Profiles[static_cast<unsigned>(K)];
    const double Cos = std::cos(M.Heading), Sin = std::sin(M.Heading);
    const double Forward = M.X*Cos + M.Y*Sin, Side = -M.X*Sin + M.Y*Cos;
    const double Limit = P.TopSpeed*SpeedScale;
    M.Steering = Approach(M.Steering, C.Turn, 3.2*Dt);
    if (Aircraft(K))
    {
        const double TargetYaw = Powered ? M.Steering*P.SteerDegrees*Pi/180. : 0.;
        M.YawRate = Approach(M.YawRate, TargetYaw, Dt*1.45);
        const double Drive = Powered ? P.Acceleration*C.Throttle : 0.;
        const double Drag = P.Acceleration/Limit;
        M.X += (Cos*Drive - Drag*M.X)*Dt;
        M.Y += (Sin*Drive - Drag*M.Y)*Dt;
        M.Z = Approach(M.Z, Powered ? C.Lift*480. : -950., (Powered ? 340. : 650.)*Dt);
        if (Grounded && M.Z<=0.) { M.Z=0.; M.X=Approach(M.X,0.,550.*Dt); M.Y=Approach(M.Y,0.,550.*Dt); }
        M.Heading += M.YawRate*Dt;
        return;
    }
    if (!Grounded) { M.Z -= 980.*Dt; return; }
    const bool Pedals = K==Kind::Bicycle;
    const bool Reverse = C.Throttle < 0.;
    // Walk the light vehicles backwards, even with the motor off.
    const bool FootReverse = Reverse && CanFootReverse(K);
    const double ReverseLimit = FootReverse ? 115. : Limit*.22;
    const double Acceleration = FootReverse ? 145. : P.Acceleration;
    double Drive = (Powered || Pedals || FootReverse) ? C.Throttle*Acceleration : 0.;
    if (Pedals && C.Throttle>0 && !C.Brake)
    {
        const double Cadence = .58 + .88*std::clamp(std::abs(Forward)/Limit,0.,1.);
        M.Crank = std::fmod(M.Crank + Dt*Cadence*2.*Pi,2.*Pi);
        Drive *= .28 + 1.38*std::pow(std::sin(M.Crank),2.);
        if (Assist && Powered) Drive += 195.*C.Throttle;
    }
    const bool Braking = C.Brake || (Reverse && Forward>0.);
    if (Braking)
        Drive=0.;
    else if (Drive<0.)
        Drive=std::max(Drive, (std::min(Forward, -ReverseLimit)-Forward)/Dt);
    else if (Forward>Limit)
        Drive=0.;
    const double Budget = P.Grip*Traction;
    const double Rolling = P.RollingDrag + .000045*Forward*Forward;
    const double Stop = Rolling + (Braking ? P.Brake : 0.);
    const double LongAccel = std::clamp(Drive + (Approach(Forward,0.,Stop*Dt)-Forward)/Dt,-Budget,Budget);
    const double SideBudget = std::sqrt(std::max(0.,Budget*Budget-LongAccel*LongAccel));
    const double SideAccel = std::clamp(-Side*8.,-SideBudget,SideBudget);
    const double Angle = M.Steering*P.SteerDegrees*Pi/180./(1.+1.5*std::abs(Forward)/Limit);
    M.YawRate = Approach(M.YawRate, std::clamp(Forward/P.Wheelbase*std::tan(Angle),-1.8,1.8), Dt*3.4);
    M.Heading += M.YawRate*Dt;
    M.X += (Cos*LongAccel-Sin*SideAccel+SlopeX)*Dt;
    M.Y += (Sin*LongAccel+Cos*SideAccel+SlopeY)*Dt;
}
}
