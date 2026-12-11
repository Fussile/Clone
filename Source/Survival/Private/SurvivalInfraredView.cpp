#include "SurvivalCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SurvivalGear.h"
#include "SurvivalWeaponMods.h"
#include "SurvivalWorldState.h"

ASurvivalCharacter::ENightDevice ASurvivalCharacter::WornNightDevice() const
{
    ENightDevice Device = ENightDevice::None;
    for (const FIntVector& Worn : WornGear)
    {
        if (Worn.X < 0 || Worn.X >= UE_ARRAY_COUNT(SurvivalGear)) continue;
        const FStringView Id(SurvivalGear[Worn.X].Id);
        if (Id == TEXT("ir_binoculars")) return ENightDevice::Binoculars;
        if (Id == TEXT("quad_night_vision_goggle") || Id == TEXT("nvg_phosphor") ||
            Id == TEXT("tactical_modern_helmet_w_nvgs")) Device = ENightDevice::Goggles;
    }
    return Device;
}

bool ASurvivalCharacter::HeldLightOn() const
{
    const int32 Id = Toolbelt[ActiveHotbarSlot].WeaponId;
    return WeaponItems.IsValidIndex(Id) && WeaponItems[Id].bLightOn;
}

void ASurvivalCharacter::TogglePersonalLight()
{
    if (HealthPoints <= 0 || bInventoryOpen) return;
    const int32 Id = Toolbelt[ActiveHotbarSlot].WeaponId;
    if (!bBuildMode && WeaponItems.IsValidIndex(Id) &&
        (WeaponItems[Id].Mods & ((1ull << Flashlight) | (1ull << IRIlluminator))))
    {
        auto& Weapon = WeaponItems[Id];
        Weapon.bLightOn = !Weapon.bLightOn;
        if (WhiteLamp.IsValid()) WhiteLamp->SetVisibility(Weapon.bLightOn);
    }
    else if (WornNightDevice() != ENightDevice::None)
    {
        bNightVisionOn = !bNightVisionOn;
    }
}

void ASurvivalCharacter::UpdateSensorView(FPostProcessSettings& Settings, TObjectPtr<UMaterialInstanceDynamic>& Sensor,
    bool bEnabled, bool bPhosphor, const FVector& Eye, bool bBinocularMask)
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

    Sensor->SetScalarParameterValue(TEXT("BinocularMask"),bBinocularMask ? 1.f : 0.f);
    Sensor->SetVectorParameterValue(TEXT("Tint"), bPhosphor ? FLinearColor(.58f, 1.f, .70f) : FLinearColor::White);
    const auto SetEmitter = [&](const USceneComponent* Emitter, FName OriginName, FName AxisName)
    {
        const FVector Origin = Emitter ? Emitter->GetComponentLocation() - Eye : FVector::ZeroVector;
        const FVector Axis = Emitter ? Emitter->GetForwardVector() : FVector::ZeroVector;
        Sensor->SetVectorParameterValue(OriginName, FLinearColor(Origin.X, Origin.Y, Origin.Z, 0.f));
        Sensor->SetVectorParameterValue(AxisName, FLinearColor(Axis.X, Axis.Y, Axis.Z, 0.f));
    };
    SetEmitter(HeldLightOn() ? InfraredFlood.Get() : nullptr, TEXT("FloodOrigin"), TEXT("FloodAxis"));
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
    const ENightDevice Device = WornNightDevice();
    if (Device == ENightDevice::None || HealthPoints <= 0) bNightVisionOn = false;
    const bool bGoggles = bNightVisionOn;
    UpdateSensorView(FirstPersonCamera->PostProcessSettings, CameraSensor, bGoggles && !bThirdPerson,
        true, FirstPersonCamera->GetComponentLocation(),Device == ENightDevice::Binoculars);
    UpdateSensorView(ThirdPersonCamera->PostProcessSettings, CameraSensor, bGoggles && bThirdPerson,
        true, ThirdPersonCamera->GetComponentLocation(),Device == ENightDevice::Binoculars);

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
