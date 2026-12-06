#pragma once

#include "GameFramework/Character.h"
#include "SurvivalImpact.h"
#include "SurvivalResident.generated.h"

class UAnimSequence;
class UStaticMesh;
class ASurvivalCharacter;

UCLASS()
class ASurvivalResident : public ACharacter
{
    GENERATED_BODY()
public:
    ASurvivalResident();
    static ASurvivalResident* SpawnAt(UWorld& World, FVector At, int32 Look, uint8 Outfit, int32 Stage, int32 SavedHealth);
    bool UsesFists() const { return Identity==9 && OutfitIndex%2==0; }
    int32 ArmorAt(SurvivalImpact::Zone Zone) const
    {
        if (Zone==SurvivalImpact::Zone::Head) return OutfitIndex==5 ? 1 : 0;
        if (Zone!=SurvivalImpact::Zone::Torso) return 0;
        return OutfitIndex%4==1 ? 2 : OutfitIndex%4==2 ? 1 : 0;
    }
    void Ignite(){ BurnRemaining=3.f; }
    bool IsRaider() const { return Identity >= 6; }
    int32 HealthRemaining() const { return Health; }
    FString Description() const;
    FString Greeting() const;
    virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer) override;
    virtual void Tick(float Dt) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY(Replicated)
    uint8 Identity = 0;
    UPROPERTY(Replicated)
    uint8 OutfitIndex = 0;
    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> Idle;
    UPROPERTY(Transient)
    TObjectPtr<UAnimSequence> Walk;
    void FitPart(UStaticMesh* Asset, FName Bone, FVector Dimensions, FVector Offset);
    void StepAI(double Now);
    bool CanSee(const ASurvivalCharacter& Player) const;
    FVector Home, PatrolGoal;
    FVector DesiredMove = FVector::ZeroVector;
    double NextDecision = 0.;
    double ChoosePatrolAt = 0., ReadyAt = 0.;
    TWeakObjectPtr<ASurvivalCharacter> LastTarget;
    bool bWalking = false;
    float BurnRemaining=0.f, BurnFraction=0.f;
    int32 Tier = 1, Health = 115;
};
