#pragma once

#include "GameFramework/Actor.h"
#include "SurvivalFauna.h"
#include "SurvivalVitals.h"
#include "SurvivalWildlife.generated.h"

class ASurvivalCharacter;
class USkeletalMeshComponent;
class UBoxComponent;
class UStaticMeshComponent;

UCLASS()
class ASurvivalWildlife : public AActor
{
    GENERATED_BODY()

public:
    ASurvivalWildlife();
    static void Populate(ASurvivalCharacter& Player);
    static void LeaveZombieBody(USkeletalMeshComponent& Source, const FVector& Ground);
    static bool CanHarvest(ESurvivalItem Tool);
    FString Prompt(ESurvivalItem Tool) const;
    bool IsCarcass() const { return bDead; }
    void HarvestWith(ASurvivalCharacter& Player, ESurvivalItem Tool);
    virtual float TakeDamage(float Amount,const FDamageEvent& Event,AController* InstigatorController,AActor* Source) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    virtual void BeginPlay() override;
    virtual void Tick(float Seconds) override;
    UFUNCTION() void RefreshBody();
    void Settle();
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Legs;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Wings;
    float StridePhase = 0.f;
    SurvivalFauna::Species Species() const { return static_cast<SurvivalFauna::Species>(Kind); }
    UPROPERTY() TObjectPtr<UBoxComponent> Bounds;
    UPROPERTY() TObjectPtr<USceneComponent> Figure;
    UPROPERTY(ReplicatedUsing=RefreshBody) uint8 Kind = 0;
    UPROPERTY(ReplicatedUsing=RefreshBody) bool bDead = false;
    UPROPERTY(ReplicatedUsing=RefreshBody) TObjectPtr<class USkeletalMesh> CorpseMesh;
    TArray<FSurvivalIngredient> Remaining;
    bool bCut = false;
    float Health = 0;
    float Alarm = 0;
    double NextTurn = 0, NextStrike = 0;
    FVector Home = FVector::ZeroVector, Heading = FVector::ForwardVector;
};
