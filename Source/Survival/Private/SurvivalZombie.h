#pragma once

#include "GameFramework/Character.h"
#include "SurvivalImpact.h"
#include "SurvivalZombie.generated.h"

class ASurvivalCharacter;
class UAnimSequence;

UENUM()
enum class EEncounterEnemy : uint8 { Walker, Runner, Hound, Toxic };

UCLASS()
class ASurvivalZombie : public ACharacter
{
    GENERATED_BODY()

public:
    ASurvivalZombie();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    static ASurvivalZombie* SpawnOnGround(UWorld& World, const FVector& Around,
        EEncounterEnemy Kind, int32 Stage, bool bHorde,uint8 Armor=0);
    int32 ArmorAt(SurvivalImpact::Zone Zone) const;
    void Ignite(){ BurnRemaining=3.f; }
    int32 ThreatCost() const;
    bool IsPursuing(const ASurvivalCharacter& Player, double Now) const;
    void HitByShot(ASurvivalCharacter* Shooter, int32 Damage);

protected:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    friend class FEquippedHandlingTest;
    bool ProbePath(const FVector& Destination, FHitResult& Hit) const;
    void UpdatePerception(double Now);
    FVector ChooseMoveDirection(const FVector& Desired);
    void RememberTarget(const ASurvivalCharacter& Target, double Now);

    void UpdateLocomotion(bool bMoving);
    void ApplyAttack();
    void FitArmor();

    UPROPERTY(EditAnywhere, Category = "Survival", meta = (ClampMin = "0"))
    float AggroRange = 0.0f;

    UPROPERTY(EditAnywhere, Category = "Survival")
    bool bIsRunner = false;

    TWeakObjectPtr<const ASurvivalCharacter> PursuedPlayer;
    FVector Home = FVector::ZeroVector;
    FVector LastKnownLocation = FVector::ZeroVector;
    double SearchUntil = -1.0;
    double NextVoice = 0.;
    double NextPain = 0.;
    double NextSenseTime = 0.0;
    double DetourSide = 1.0;
    UPROPERTY(Replicated)
    EEncounterEnemy EnemyKind = EEncounterEnemy::Walker;
    UPROPERTY(Replicated)
    uint8 ArmorMask=0;
    float BurnRemaining=0.f, BurnFraction=0.f;
    int32 StageBonus = 0;
    int32 ContactDamage = 15;
    int32 Health = 90;
    double NextAttackTime = 0.0;
    double AttackImpactTime = -1.0;
    FVector AttackDirection = FVector::ZeroVector;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> IdleAnimation;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> WalkAnimation;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> AttackAnimation;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> ActiveAnimation;
};
