#pragma once
#include "Components/ActorComponent.h"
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
    void Shot(bool Rifle, bool Suppressed);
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
    float Room=0, ProbeTimer=0, StepDistance=0;
    int32 Step=0, NextCue=0;
};
