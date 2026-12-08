#pragma once

#include "Components/SkeletalMeshComponent.h"
#include "SurvivalBodyMesh.generated.h"

// Retain the locomotion pose below the shoulders while matching the held rig.
UCLASS()
class USurvivalBodyMesh : public USkeletalMeshComponent
{
    GENERATED_BODY()
protected:
    virtual void FinalizeBoneTransform() override;
};
