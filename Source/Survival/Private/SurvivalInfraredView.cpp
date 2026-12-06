#include "SurvivalCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SurvivalGear.h"
#include "SurvivalWorldState.h"

bool ASurvivalCharacter::HasNightVisionGear() const
{
    return WornGear.ContainsByPredicate([](FIntVector Worn)
    {
        const int32 Gear=Worn.X;
        if (Gear < 0 || Gear >= UE_ARRAY_COUNT(SurvivalGear)) return false;
        const TCHAR* Id = SurvivalGear[Gear].Id;
        return FCString::Strcmp(Id, TEXT("nvg_phosphor")) == 0 ||
               FCString::Strcmp(Id, TEXT("quad_night_vision_goggle")) == 0 ||
               FCString::Strcmp(Id, TEXT("tactical_modern_helmet_w_nvgs")) == 0;
    });
}

void ASurvivalCharacter::UpdateSensorView(FPostProcessSettings& Settings, TObjectPtr<UMaterialInstanceDynamic>& Sensor,
    bool bEnabled, bool bPhosphor, const FVector& Eye)
{
    auto& SensorBlendables = Settings.WeightedBlendables.Array;
    if (!bEnabled)
    {
        if (Sensor)
            SensorBlendables.RemoveAll([&Sensor](const FWeightedBlendable& Layer){ return Layer.Object.Get() == Sensor.Get(); });
        return;
    }
    if (!bTriedInfraredMaterial)
    {
        bTriedInfraredMaterial = true;
        InfraredMaterial = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Art/Crossroads/Arsenal/M_InfraredView.M_InfraredView"));
    }
    if (!InfraredMaterial) return;
    if (!Sensor) Sensor = UMaterialInstanceDynamic::Create(InfraredMaterial.Get(), this);
    if (!Sensor) return;
    if (!SensorBlendables.ContainsByPredicate([&Sensor](const FWeightedBlendable& Layer){ return Layer.Object.Get() == Sensor.Get(); }))
        SensorBlendables.Emplace(1.f, Sensor.Get());

    Sensor->SetVectorParameterValue(TEXT("Tint"), bPhosphor ? FLinearColor(.58f, 1.f, .70f) : FLinearColor::White);
    const auto SetEmitter = [&](const USceneComponent* Emitter, FName OriginName, FName AxisName)
    {
        const FVector Origin = Emitter ? Emitter->GetComponentLocation() - Eye : FVector::ZeroVector;
        const FVector Axis = Emitter ? Emitter->GetForwardVector() : FVector::ZeroVector;
        Sensor->SetVectorParameterValue(OriginName, FLinearColor(Origin.X, Origin.Y, Origin.Z, 0.f));
        Sensor->SetVectorParameterValue(AxisName, FLinearColor(Axis.X, Axis.Y, Axis.Z, 0.f));
    };
    SetEmitter(InfraredFlood.Get(), TEXT("FloodOrigin"), TEXT("FloodAxis"));
    SetEmitter(InfraredSpot.Get(), TEXT("SpotOrigin"), TEXT("SpotAxis"));
}

void ASurvivalCharacter::UpdatePersonalLights()
{
    if (AimFocusMaterial)
    {
        const float Aim = bThirdPerson || bInventoryOpen || bBuildMode || HealthPoints <= 0 ? 0.f :
            (IsSidearmSelected() ? AimBlend : RifleADS);
        auto& Passes = FirstPersonCamera->PostProcessSettings.WeightedBlendables.Array;
        const int32 Pass = Passes.IndexOfByPredicate([this](const FWeightedBlendable& Entry)
            { return Entry.Object.Get() == AimFocusMaterial.Get(); });
        if (Aim > .001f)
        {
            if (Pass == INDEX_NONE) Passes.Emplace(1.f, AimFocusMaterial.Get());
            AimFocusMaterial->SetScalarParameterValue(TEXT("Aim"), Aim);
        }
        else if (Pass != INDEX_NONE) Passes.RemoveAt(Pass);
    }
    const bool bGoggles = HealthPoints > 0 && HasNightVisionGear();
    UpdateSensorView(FirstPersonCamera->PostProcessSettings, CameraSensor, bGoggles && !bThirdPerson,
        true, FirstPersonCamera->GetComponentLocation());
    UpdateSensorView(ThirdPersonCamera->PostProcessSettings, CameraSensor, bGoggles && bThirdPerson,
        true, ThirdPersonCamera->GetComponentLocation());

    const double Now = GetWorld()->GetTimeSeconds();
    if (WhiteLamp.IsValid() && Now >= NextLampUpdate)
    {
        NextLampUpdate = Now + .25;
        const auto* Climate = GetWorld()->GetGameState<ASurvivalWorldState>();
        const double Sun = Climate ? Climate->SolarExposure(GetActorLocation()) : 0.;
        const double Day = FMath::SmoothStep(.02, .45, Sun);
        WhiteLamp->SetIntensity(static_cast<float>(FMath::Lerp(2100., 550., Day)));
    }
}
