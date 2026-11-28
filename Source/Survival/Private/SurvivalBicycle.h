#pragma once

#include "GameFramework/Actor.h"
#include "SurvivalVitals.h"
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
    static constexpr int32 ModCount = 2;
    bool IsElectric() const { return bElectric; }
    const TCHAR* VehicleName() const { return bElectric ? TEXT("Electric scooter") : TEXT("Bicycle"); }
    const TCHAR* PartName(int32 Slot) const;
    const TCHAR* ModName(int32 Slot) const;
    static bool AcceptsCargo(ESurvivalItem Item);
    int32 Quality() const;
    int32 ExpansionSlots() const;
    bool CanAccess(const ASurvivalCharacter& Player) const;
    bool CanRide() const;
    float RidingSpeed() const;
    int32 CargoLimit() const;
    bool TransferCargo(ESurvivalItem Item, bool bDeposit);
    bool Service(int32 Slot, bool bRemove, TArray<int32>& CarriedParts);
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
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(Replicated) float Charge=0.f;
    UPROPERTY(Replicated) bool bBraking=false;
    float SpareCharge=0.f;
protected:
    explicit ASurvivalBicycle(bool bScooter);
private:
    bool bElectric=false;
    float LastSpeed=0.f;
    float RegenReserve=0.f;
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
