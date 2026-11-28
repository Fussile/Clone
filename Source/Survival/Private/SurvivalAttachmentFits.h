#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "SurvivalAttachmentFits.generated.h"

UCLASS(Config=Game, DefaultConfig)
class USurvivalAttachmentFits : public UObject
{
    GENERATED_BODY()
public:
    // Socket axes, in weapon centimetres. Keys identify the firearm and attachment.
    UPROPERTY(Config) TMap<FName,FTransform> Offsets;
};
