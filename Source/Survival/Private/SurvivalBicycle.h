#pragma once

#include "GameFramework/Actor.h"
#include "SurvivalVitals.h"
#include "VehicleDynamics.h"
#include "SurvivalBicycle.generated.h"

class APlayerState;
class UInstancedStaticMeshComponent;
class ASurvivalCharacter;

UCLASS()
class ASurvivalBicycle : public AActor
{
    GENERATED_BODY()
public:
    ASurvivalBicycle();
    static constexpr int32 PartCount = 4;
    VehicleDynamics::Kind Kind() const { return VehicleKind; }
    bool IsElectric() const;
    bool IsAircraft() const { return VehicleDynamics::Aircraft(VehicleKind); }
    bool CanConvert() const;
    bool HasBatteryBay() const;
    int32 BatteryQuality() const;
    int32 ModCount() const;
    int32 ModThreshold(int32 Slot) const;
    ESurvivalItem ModItem(int32 Slot) const;
    const TCHAR* VehicleName() const;
    void SetDriveInput(float Throttle, float Steer, float Lift, bool Brake);
    bool CanPark() const;
    bool IsGrounded() const { return bOnGround; }
    FVector DriveVelocity() const { return FVector(Motion.X, Motion.Y, Motion.Z); }
    float SeatHeight() const;
    float ExitDistance() const;
    bool RefuelFromCargo(ESurvivalItem Grade);
    bool ExchangeBattery(int32& HeldQuality, float& HeldCharge, bool Remove);
    UPROPERTY(Replicated) float Benzine = 0.f;
    UPROPERTY(Replicated) int32 ConversionBattery = 0;
    const TCHAR* PartName(int32 Slot) const;
    const TCHAR* ModName(int32 Slot) const;
    static bool AcceptsCargo(ESurvivalItem Item);
    int32 Quality() const;
    int32 ExpansionSlots() const;
    bool CanAccess(const ASurvivalCharacter& Player) const;
    bool CanRide() const;
    int32 CargoLimit() const;
    bool TransferCargo(ESurvivalItem Item, bool bDeposit);
    bool Service(int32 Slot, bool bRemove, TArray<int32>& CarriedParts, int32 PouchOffset);
    void ToggleLock(ASurvivalCharacter& Player);
    void Mount(ASurvivalCharacter& Player);
    void Park();
    UPROPERTY(Replicated) TObjectPtr<ASurvivalCharacter> Rider;
    UPROPERTY(Replicated) TObjectPtr<APlayerState> LockOwner;
    UPROPERTY(EditAnywhere, ReplicatedUsing=RefreshParts, Category="Bicycle") TArray<int32> Parts;
    UPROPERTY(EditAnywhere, Replicated, Category="Bicycle") TArray<int32> Spares;
    UPROPERTY(Replicated) int32 Revision = 0;
    UPROPERTY(ReplicatedUsing=RefreshParts) uint8 Mods = 0;
    UPROPERTY(Replicated) TArray<int32> Cargo;
    TArray<FStoredGenerator> CargoGenerators;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(Replicated) float Charge=0.f;
    UPROPERTY(Replicated) bool bBraking=false;
    float SpareCharge=0.f;
protected:
    explicit ASurvivalBicycle(VehicleDynamics::Kind InKind);
private:
    VehicleDynamics::Kind VehicleKind;
    VehicleDynamics::Motion Motion;
    VehicleDynamics::Controls Input;
    double LastInputTime = -1.;
    double NextSurfaceSample = 0.;
    float SurfaceGrip = 1.f;
    bool bOnGround = true;
    bool bSettling = false;
    UPROPERTY(Replicated) float VisualSpeed = 0.f;
    UPROPERTY(Replicated) float VisualSteering=0.f;
    UPROPERTY(Replicated) float CrankDegrees = 0.f;
    UPROPERTY(Replicated) float RotorSpeed = 0.f;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Cranks;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> MovingParts;
    void BuildFleetMeshes();
    void DriveStep(float Seconds);
    void AnimateVehicle(float Seconds);
    float RawInTank=0.f;
    float EngineWear=0.f;
    float LastSpeed=0.f;
    float RegenReserve=0.f;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> MotorKit;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Basket;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DistanceProxy;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ScooterParts;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Wheels;
    float WheelAngle = 0.f;
    UFUNCTION() void RefreshParts();
};

UCLASS()
class ASurvivalElectricScooter : public ASurvivalBicycle
{
    GENERATED_BODY()
public:
    ASurvivalElectricScooter();
};

UCLASS()
class ASurvivalDirtbike : public ASurvivalBicycle
{
    GENERATED_BODY()
public:
    ASurvivalDirtbike();
};

UCLASS()
class ASurvivalPickup : public ASurvivalBicycle
{
    GENERATED_BODY()
public:
    ASurvivalPickup();
};

UCLASS()
class ASurvivalScrapHelicopter : public ASurvivalBicycle
{
    GENERATED_BODY()
public:
    ASurvivalScrapHelicopter();
};

UCLASS()
class ASurvivalQuadrotor : public ASurvivalBicycle
{
    GENERATED_BODY()
public:
    ASurvivalQuadrotor();
};
