#pragma once

#include "GameFramework/Actor.h"
#include "SurvivalAmmo.h"
#include "SurvivalRound.generated.h"

class USphereComponent;
class UProjectileMovementComponent;

UCLASS()
class ASurvivalRound : public AActor
{
    GENERATED_BODY()

public:
    ASurvivalRound();
    void SetCartridge(ESurvivalItem Item);
    void SetArrow(float Damage, float Speed);
    void SetRifleRound(float BaseDamage);
    void SetRaiderDamage(int32 Damage,bool Rifle) { RaiderDamage = Damage; bRifleRound=Rifle; }
    void SetResidentOnly() { bResidentOnly = true; }

protected:
    virtual void BeginPlay() override;

private:
    ESurvivalItem Cartridge = ESurvivalItem::Rounds;
    void AttachArrowMesh();
    int32 RaiderDamage = 0;
    bool bResidentOnly = false;
    float ArrowDamage = 0.f;
    bool bRifleRound = false;
    float RifleBaseDamage = 0.0f;

    UFUNCTION()
    void HandleImpact(const FHitResult& Hit);

    UPROPERTY()
    TObjectPtr<USphereComponent> Collision;

    UPROPERTY()
    TObjectPtr<UProjectileMovementComponent> Movement;
};
