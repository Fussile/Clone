#include "VehicleDynamics.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalRideDynamics, "Survival.Vehicles.MomentumAndPower",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalRideDynamics::RunTest(const FString& Parameters)
{
    using namespace VehicleDynamics;
    const double Dt=1./60.;
    const auto StopDistance=[Dt](double Grip)
    {
        Motion M; M.X=600.;
        Controls Brake; Brake.Brake=true;
        double Distance=0.;
        for (int I=0; I<600 && M.X>.01; ++I)
        {
            Step(Kind::Bicycle,M,Brake,Dt,Grip,true,false,false,1.,0.,0.);
            Distance+=M.X*Dt;
        }
        return Distance;
    };
    TestTrue(TEXT("Service braking takes several metres from 6 m/s"),StopDistance(1.)>250.);
    TestTrue(TEXT("Limited adhesion increases stopping distance"),StopDistance(.44)>1.5*StopDistance(1.));
    Motion Coast; Coast.X=600.;
    Step(Kind::Bicycle,Coast,{},Dt,1.,true,false,false,1.,0.,0.);
    TestTrue(TEXT("Releasing drive preserves momentum"),Coast.X>590. && Coast.X<600.);
    Controls Turn; Turn.Turn=1.;
    Motion Standing;
    for (int I=0; I<60; ++I) Step(Kind::Bicycle,Standing,Turn,Dt,1.,true,false,false,1.,0.,0.);
    TestTrue(TEXT("Turning the bars while stationary leaves the heading unchanged"),Standing.Heading==0.);
    Coast.Heading=.5;
    Step(Kind::Bicycle,Coast,Turn,Dt,.45,true,false,false,1.,0.,0.);
    TestTrue(TEXT("Tyres redirect velocity progressively"),Coast.Y>0. && Coast.Y<10.);

    Controls Drive; Drive.Throttle=1.;
    Motion DeadSpot,PowerStroke; PowerStroke.Crank=.5*Pi;
    Step(Kind::Bicycle,DeadSpot,Drive,Dt,1.,true,false,false,1.,0.,0.);
    Step(Kind::Bicycle,PowerStroke,Drive,Dt,1.,true,false,false,1.,0.,0.);
    TestTrue(TEXT("A downstroke delivers more drive than a dead spot"),PowerStroke.X>3.*DeadSpot.X);
    Motion Human,Assisted,Empty,Gas,Electric,Drained;
    for (int I=0; I<60; ++I)
    {
        Step(Kind::Bicycle,Human,Drive,Dt,1.,true,false,false,1.,0.,0.);
        Step(Kind::Bicycle,Assisted,Drive,Dt,1.,true,true,true,1.,0.,0.);
        Step(Kind::Bicycle,Empty,Drive,Dt,1.,true,false,true,1.,0.,0.);
        Step(Kind::Dirtbike,Gas,Drive,Dt,1.,true,true,false,1.,0.,0.);
        Step(Kind::Dirtbike,Electric,Drive,Dt,1.,true,true,true,1.,0.,0.);
        Step(Kind::Dirtbike,Drained,Drive,Dt,1.,true,false,true,1.,0.,0.);
    }
    TestTrue(TEXT("Pedals work on an empty battery; a charged kit assists"),Human.X>0. && Empty.X==Human.X && Assisted.X>Human.X);
    TestTrue(TEXT("Either dirtbike drive needs energy to accelerate"),Gas.X>0. && Electric.X>0. && Drained.X==0.);
    Controls Reverse;
    Reverse.Throttle = -1.;
    for (const auto GroundKind : {Kind::Bicycle, Kind::Scooter, Kind::Dirtbike, Kind::Pickup})
    {
        const bool PoweredReverse = GroundKind == Kind::Pickup;
        Motion Reversing;
        Reversing.X = 200.;
        Step(GroundKind, Reversing, Reverse, Dt, 1., true, PoweredReverse, false, 1., 0., 0.);
        TestTrue(TEXT("S brakes forward travel before reversing"), Reversing.X > 0. && Reversing.X < 200.);
        for (int I = 0; I < 300; ++I)
            Step(GroundKind, Reversing, Reverse, Dt, 1., true, PoweredReverse, false, 1., 0., 0.);
        const double Limit = PoweredReverse ? Profiles[static_cast<unsigned>(GroundKind)].TopSpeed*.22 : 115.;
        TestTrue(TEXT("Holding S rolls backwards at limited speed"), Reversing.X < -50. && Reversing.X >= -Limit);
        Controls Brake = Reverse;
        Brake.Brake = true;
        for (int I = 0; I < 120; ++I)
            Step(GroundKind, Reversing, Brake, Dt, 1., true, PoweredReverse, false, 1., 0., 0.);
        TestTrue(TEXT("Space holds a vehicle stopped despite reverse input"), std::abs(Reversing.X) < .01);
    }
    Motion EmptyPickup;
    Step(Kind::Pickup, EmptyPickup, Reverse, Dt, 1., true, false, false, 1., 0., 0.);
    TestTrue(TEXT("A pickup needs power to reverse"), EmptyPickup.X == 0.);
    for (const auto AircraftKind : {Kind::Helicopter,Kind::Quadrotor})
    {
        Controls Lift; Lift.Lift=1.;
        Motion Backwards;
        Step(AircraftKind, Backwards, Reverse, Dt, 1., false, true, false, 1., 0., 0.);
        TestTrue(TEXT("S drives powered aircraft backwards in flight"), Backwards.X < 0.);
        Motion Flight;
        Step(AircraftKind,Flight,Lift,Dt,1.,true,true,false,1.,0.,0.);
        TestTrue(TEXT("Powered rotorcraft can lift off"),Flight.Z>0.);
        for (int I=0; I<60; ++I) Step(AircraftKind,Flight,{},Dt,1.,false,false,false,1.,0.,0.);
        TestTrue(TEXT("Loss of power produces a descent"),Flight.Z<0.);
    }
    return true;
}
#endif
