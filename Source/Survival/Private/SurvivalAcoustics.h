#pragma once
#include "Components/ActorComponent.h"
#include "SurvivalSoundEvents.h"
#include "SurvivalAcoustics.generated.h"

class USoundWave;
class USoundAttenuation;
class UAudioComponent;

UCLASS()
class USurvivalAcoustics : public UActorComponent
{
    GENERATED_BODY()
public:
    USurvivalAcoustics();
    void Landing(const FHitResult& Floor);
    void Shot(int32 Model, bool Suppressed);
    void Action(ESurvivalSound Sound);
    static void WorldEvent(AActor* Source, ESurvivalSound Sound, const FVector& At, float Pitch=1.f);
    void Listen(ESurvivalSound Sound, const FVector& At, float Pitch);

    void ShellSeated() { Cue(3, 1.f); }
    void Reload(float Progress, float Duration, bool Rifle, bool MagazineTrack);
    virtual void TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Fn) override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UFUNCTION(Server,Unreliable) void ServerCue(uint8 Cue,float Gain);
    UFUNCTION(NetMulticast,Unreliable) void MulticastCue(uint8 Cue,float Gain);
    void Cue(uint8 Id,float Gain);
    void Play(uint8 Id,float Gain);
    UAudioComponent* Emit(FName Name,FVector At,float Volume,float Pitch,USoundAttenuation* Attenuation);
    void UpdateRoom();
    UPROPERTY(Transient) TMap<FName,TObjectPtr<USoundWave>> Sounds;
    UPROPERTY(Transient) TMap<FName,TObjectPtr<UAudioComponent>> Loops;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> NearSound;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> FarSound;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> Handling;
    float WaterProbeTimer=0, RiverLevel=0;
    float Room=0, ProbeTimer=0, StepDistance=0;
    int32 Step=0, NextCue=0;
};
