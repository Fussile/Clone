#pragma once

#include "GameFramework/GameStateBase.h"
#include "SurvivalClimate.h"
#include "SurvivalWorldState.generated.h"

class ADirectionalLight;
class UBillboardComponent;
class AExponentialHeightFog;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UMaterialParameterCollection;
class UMaterialInstanceDynamic;

USTRUCT()
struct FSurvivalClimateClock
{
    GENERATED_BODY()

    UPROPERTY()
    double MinuteAtSync = SurvivalClimate::StartMinute;
    UPROPERTY()
    double ServerSecondsAtSync = 0.;
    UPROPERTY()
    float DaySeconds = SurvivalClimate::DaySeconds;
};

USTRUCT()
struct FClearedSnowCell
{
    GENERATED_BODY()
    UPROPERTY() FIntPoint Cell = FIntPoint::ZeroValue;
    UPROPERTY() float SnowfallAtClear=0;
};

UCLASS()
class ASurvivalWorldState : public AGameStateBase
{
    GENERATED_BODY()

public:
    ASurvivalWorldState();
    static constexpr int32 SnowCellCm=150;
    float LocalWindSpeed() const { return WindVelocity.Size(); }
    float GetSnowDepth() const { return DepthCm; }
    float SnowAt(const FVector& Position) const;
    bool ClearSnowAt(const FVector& Ground, AActor* Ignore);
    bool IsSnowExposed(const FVector& Ground,AActor* Ignore) const;
    bool IsUnderWater(const FVector& Ground) const;
    UMaterialInterface* GetSnowMaterial() const { return SnowMaterial.Get(); }
    double GetCalendarMinute() const;
    double GetAmbientTemperature(const FVector& Position) const;
    SurvivalClimate::FWeather WeatherAt(const FVector& Position) const;
    double SolarExposure(const FVector& Position) const;
    void SetClock(double Minute, float DaySeconds);
    void SetHordeEclipse(bool bActive);
    void PreviewWeather(int32 Kind);
    bool IsHordeEclipse() const { return bHordeEclipse; }
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    void FindSkyLights();
    void BuildCloudLayer();
    void UpdateMoonDisc(const FVector& Eye, double Angle, double Phase, double Cover);
    void UpdateSky(const FVector& Focus);
    void BuildPrecipitation();
    void UpdatePrecipitation(float DeltaSeconds, const FVector& Eye, const SurvivalClimate::FWeather& Weather);

    UPROPERTY(Replicated)
    FSurvivalClimateClock Clock;
    UPROPERTY(Replicated)
    int32 WeatherSeed = 0;
    UPROPERTY(Replicated)
    int32 WeatherPreview = INDEX_NONE;
    UPROPERTY(Replicated)
    bool bHordeEclipse = false;

    UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> ClimateMaterial;
    FVector WindVelocity = FVector::ZeroVector;
    float WindExposure = 0.f;
    UPROPERTY(Replicated) float DepthCm=0;
    UPROPERTY(Replicated) float TotalFallCm=0;
    UPROPERTY(ReplicatedUsing=RefreshClearedSnow) TArray<FClearedSnowCell> Cleared;
    TMap<FIntPoint, float> ClearedAt;
    UFUNCTION() void RefreshClearedSnow();
    UPROPERTY() TObjectPtr<class USurvivalSnowSurface> SnowSurface;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SnowMaterial;
    TWeakObjectPtr<class USkyLightComponent> FillSky;
    UPROPERTY(Transient) TObjectPtr<class APostProcessVolume> EclipseExposure;
    UPROPERTY(Transient) TObjectPtr<class APostProcessVolume> FrostVolume;
    bool bFrostVisible=false;
    double NextFrostScan=0.;
    float FillIntensity=1;
    float AccumulationTime=0;
    double TerrainBaseZ = 0.;
    TWeakObjectPtr<ADirectionalLight> Sun;
    TWeakObjectPtr<ADirectionalLight> Moon;
    float SunIntensity = 6.f;
    float MoonIntensity = .75f;
    float SkyUpdateTimer = 1.f;
    float FogDensity = 0.f;
    FLinearColor FogColor = FLinearColor::Black;

    UPROPERTY(Transient)
    TObjectPtr<UBillboardComponent> MoonDisc;
    int32 LastMoonFrame = INDEX_NONE;

    UPROPERTY(Transient)
    TObjectPtr<AExponentialHeightFog> WeatherFog;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> StockCloudMaterial;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;
    float CloudCover = 0.f;

    UPROPERTY()
    TObjectPtr<UStaticMesh> RainMesh;
    UPROPERTY()
    TObjectPtr<UStaticMesh> MoteMesh;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> WeatherMeshes;

    struct FParticle
    {
        FVector Offset;
        float Scale = 1.f;
    };
    TArray<FParticle> Particles;
    TArray<FTransform> ParticleTransforms;
    int32 LastParticleKind = INDEX_NONE;
    bool bSheltered = false;
    float SkyCheckTimer = 0.f;
    float PrecipitationAlpha = 0.f;
    bool bParticlesInitialized = false;
};
