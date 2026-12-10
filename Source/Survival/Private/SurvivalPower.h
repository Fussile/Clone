#pragma once

#include "GameFramework/Actor.h"
#include "SurvivalVitals.h"
#include "SurvivalPower.generated.h"

class APlayerState;
class UStaticMeshComponent;
enum class EPowerUnit : uint8 { Battery, Solar, Generator, Lamp };

namespace ScooterPower
{
    inline float Capacity(int32 Quality) { return Quality>0 ? 50.f + .15f * FMath::Clamp(Quality,1,999) : 0.f; }
    inline float SolarGain(float Sun, float Seconds, float Room)
    {
        return FMath::Min(Room, Seconds * .55f * Sun);
    }
    inline float TravelCost(float Metres, int32 Quality) { return Metres * (.085f-.00004f*FMath::Clamp(Quality,1,999)); }
    inline float Recovered(float Before, float After)
    {
        return FMath::Max(0.f,Before*Before-After*After)*.00000065f;
    }
}

UCLASS()
class ASurvivalPower : public AActor
{
    GENERATED_BODY()
public:
    ASurvivalPower();
    static ASurvivalPower* Place(UWorld& World, const FVector& Base, const FRotator& Facing,
        EPowerUnit Type, int32 Quality, float Charge, APlayerState* Placer);
    void Initialize(EPowerUnit Type, int32 Q=0, float Energy=0.f, APlayerState* Placer=nullptr);
    bool CanUse(APlayerState* Player) const { return !InstalledBy || InstalledBy==Player; }
    EPowerUnit Type() const { return static_cast<EPowerUnit>(Kind); }
    FString Label() const;
    bool Connect(ASurvivalPower* Battery);
    bool Refuel(bool Raw=false);
    bool Service();
    static FVector ConfigureModel(EPowerUnit Type, UStaticMeshComponent& Mesh);
    FStoredGenerator PackGenerator() const { return {FuelSeconds, RawFuel, EngineCondition}; }
    void UnpackGenerator(const FStoredGenerator& State);
    UPROPERTY(Replicated) TObjectPtr<ASurvivalPower> Load;
    UPROPERTY(Replicated) int32 Quality=0;
    UPROPERTY(Replicated) float Charge=0;
    UPROPERTY(Replicated) float FuelSeconds=0;
    UPROPERTY(Replicated) float EngineCondition=100.f;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
    float RawFuel=0.f;
    virtual void BeginPlay() override;
    virtual void Tick(float Seconds) override;
    UFUNCTION() void RefreshModel();
    UPROPERTY(ReplicatedUsing=RefreshModel) uint8 Kind=0;
    UPROPERTY(Replicated) TObjectPtr<APlayerState> InstalledBy;
    UPROPERTY() TObjectPtr<class UBoxComponent> HitBox;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Model;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Wire;
    UPROPERTY() TObjectPtr<class UPointLightComponent> Bulb;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Shade;
    UPROPERTY(Replicated) bool bLit = false;
};
