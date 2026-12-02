#pragma once

#include "GameFramework/Actor.h"
#include "SurvivalOutpost.generated.h"

class ASurvivalResident;

UCLASS()
class ASurvivalOutpost : public AActor
{
    GENERATED_BODY()
public:
    ASurvivalOutpost();
    UPROPERTY(EditAnywhere, Category="Settlement", meta=(ClampMin="0", ClampMax="8"))
    int32 Profile = 0;
    UPROPERTY(EditAnywhere, Category="Settlement")
    bool bPatrol = false;
    virtual void Tick(float DeltaSeconds) override;
private:
    struct FSlot
    {
        TWeakObjectPtr<ASurvivalResident> Resident;
        int32 Health = INDEX_NONE;
        int32 Stage = 0;
    };
    FSlot Slots[3];
};
