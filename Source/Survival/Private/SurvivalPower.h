#pragma once

#include "GameFramework/Actor.h"
#include "SurvivalPower.generated.h"

class APlayerState;
enum class EPowerUnit : uint8 { Battery, Solar, Generator };

namespace ScooterPower
{
    inline float Capacity(int32 Quality) { return Quality>0 ? 50.f + .15f * FMath::Clamp(Quality,1,999) : 0.f; }
    inline float SolarGain(int32 Minutes, float Seconds, float Room)
    {
        const float Sun=FMath::Max(0.f,FMath::Sin((Minutes%1440-360)*float(PI)/720.f));
        return FMath::Min(Room,Seconds*.55f*Sun);
    }
    inline float GeneratorGain(float& Fuel, float Seconds, float Room)
    {
        const float Added=FMath::Min3(Room,Seconds*1.5f,Fuel*1.5f);
        Fuel=FMath::Max(0.f,Fuel-Added/1.5f);
        return Added;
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
    void Initialize(EPowerUnit Type, int32 Q=0, float Energy=0.f, APlayerState* Placer=nullptr);
    bool CanUse(APlayerState* Player) const { return !InstalledBy || InstalledBy==Player; }
    EPowerUnit Type() const { return static_cast<EPowerUnit>(Kind); }
    FString Label() const;
    bool Connect(ASurvivalPower* Battery);
    bool Refuel();
    UPROPERTY(Replicated) TObjectPtr<ASurvivalPower> Load;
    UPROPERTY(Replicated) int32 Quality=0;
    UPROPERTY(Replicated) float Charge=0;
    UPROPERTY(Replicated) float FuelSeconds=0;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
    virtual void BeginPlay() override;
    virtual void Tick(float Seconds) override;
    UFUNCTION() void RefreshModel();
    UPROPERTY(ReplicatedUsing=RefreshModel) uint8 Kind=0;
    UPROPERTY(Replicated) TObjectPtr<APlayerState> InstalledBy;
    UPROPERTY() TObjectPtr<class UBoxComponent> HitBox;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Model;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Wire;
};
