#include "SurvivalWorldState.h"

#include "CollisionQueryParams.h"
#include "Components/BillboardComponent.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Pawn.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMesh.h"
#include "Engine/HitResult.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "UObject/ConstructorHelpers.h"
#include "Net/UnrealNetwork.h"

namespace
{
constexpr float SkyUpdateInterval = .20f;
constexpr int32 ParticleCount = 680;
constexpr double ParticleRadius = 800.;
constexpr double ParticleHeight = 720.;

double SunElevation(double Minute, SurvivalClimate::FRegion Region)
{
    return FMath::Sin(FMath::DegreesToRadians(SurvivalClimate::SolarAngle(Minute, Region)));
}
}

ASurvivalWorldState::ASurvivalWorldState()
{
    PrimaryActorTick.bCanEverTick = true;
    // The stock meshes are hard references so they are available in a cooked build.
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Streak(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Flake(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> CloudAsset(
        TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
    StockCloudMaterial = CloudAsset.Get();
    RainMesh = Streak.Object;
    MoteMesh = Flake.Object;
}

void ASurvivalWorldState::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority()) WeatherSeed = FMath::Rand();

    const ATargetPoint* North = nullptr;
    const ATargetPoint* South = nullptr;
    for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(TEXT("CrossroadsClimateNorth"))) North = *It;
        if (It->ActorHasTag(TEXT("CrossroadsClimateSouth"))) South = *It;
    }
    if (North && South && North->GetActorLocation().Y < South->GetActorLocation().Y)
    {
        NorthY = North->GetActorLocation().Y;
        SouthY = South->GetActorLocation().Y;
        TerrainBaseZ = North->GetActorLocation().Z;
        bHasRegionalClimate = true;
    }

    if (GetNetMode() == NM_DedicatedServer) return;
    SetActorHiddenInGame(false);
    MoonDisc = NewObject<UBillboardComponent>(this);
    AddInstanceComponent(MoonDisc);
    MoonDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MoonDisc->SetHiddenInGame(false);
    MoonDisc->SetVisibility(false);
    MoonDisc->bIsScreenSizeScaled = false;
    MoonDisc->RegisterComponent();
    FindSkyLights();
    BuildCloudLayer();
    for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(TEXT("CrossroadsWeatherFog")))
        {
            WeatherFog = *It;
            break;
        }
    }
    if (!WeatherFog) WeatherFog = GetWorld()->SpawnActor<AExponentialHeightFog>();
    if (WeatherFog)
    {
        if (WeatherFog->HasAuthority() && WeatherFog->GetIsReplicated()) WeatherFog->SetReplicates(false);
        auto* Component = WeatherFog->FindComponentByClass<UExponentialHeightFogComponent>();
        if (!Component) return;
        Component->SetMobility(EComponentMobility::Movable);
        Component->SetFogDensity(0.f);
        Component->SetFogHeightFalloff(.16f);
        Component->SetStartDistance(200.f);
        Component->SetFogMaxOpacity(.96f);
        Component->SetVolumetricFog(true);
        Component->SetVolumetricFogDistance(12000.f);
        Component->SetVolumetricFogScatteringDistribution(.52f);
    }
}

void ASurvivalWorldState::FindSkyLights()
{
    for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
    {
        if (!Sun.IsValid() && It->ActorHasTag(TEXT("CrossroadsSun")))
        {
            Sun = *It;
            if (auto* Light = It->FindComponentByClass<UDirectionalLightComponent>())
            {
                SunIntensity = Light->Intensity;
                Light->SetCastShadows(true);
                Light->SetCastVolumetricShadow(true);
                Light->SetVolumetricScatteringIntensity(1.65f);
            }
        }
        if (!Moon.IsValid() && It->ActorHasTag(TEXT("CrossroadsMoon")))
        {
            Moon = *It;
            if (auto* Light = It->FindComponentByClass<UDirectionalLightComponent>())
            {
                MoonIntensity = FMath::Max(.75f, Light->Intensity);
                Light->SetLightSourceAngle(.8f);
                Light->SetVolumetricScatteringIntensity(.12f);
            }
        }
    }
}

void ASurvivalWorldState::BuildCloudLayer()
{
    if (!StockCloudMaterial) return;
    if (TActorIterator<AVolumetricCloud> Existing{GetWorld()}; Existing) return;
    auto* Clouds = GetWorld()->SpawnActor<AVolumetricCloud>();
    if (!Clouds) return;
    auto* Component = Clouds->FindComponentByClass<UVolumetricCloudComponent>();
    if (!Component) return;
    CloudMaterial = UMaterialInstanceDynamic::Create(StockCloudMaterial, this);
    Component->SetMaterial(CloudMaterial);
    Component->SetLayerBottomAltitude(1.45f);
    Component->SetLayerHeight(1.6f);
    Component->SetViewSampleCountScale(.5f);
    Component->SetReflectionViewSampleCountScale(.25f);
    Component->SetShadowViewSampleCountScale(.25f);
}

double ASurvivalWorldState::GetCalendarMinute() const
{
    return SurvivalClimate::CalendarMinute(Clock.MinuteAtSync,
        GetServerWorldTimeSeconds() - Clock.ServerSecondsAtSync, Clock.DaySeconds);
}

void ASurvivalWorldState::SetClock(double Minute, float DaySeconds)
{
    Clock.MinuteAtSync = Minute;
    Clock.ServerSecondsAtSync = GetServerWorldTimeSeconds();
    Clock.DaySeconds = DaySeconds;
    SkyUpdateTimer = SkyUpdateInterval;
    ForceNetUpdate();
}

void ASurvivalWorldState::SetHordeEclipse(bool bActive)
{
    if (bHordeEclipse == bActive) return;
    bHordeEclipse = bActive;
    ForceNetUpdate();
}

void ASurvivalWorldState::PreviewWeather(int32 Kind)
{
    WeatherPreview = Kind;
    ForceNetUpdate();
}

SurvivalClimate::FRegion ASurvivalWorldState::RegionAt(const FVector& Position) const
{
    if (!bHasRegionalClimate) return {};
    // The terrain bake maps map north to decreasing Unreal Y. Align the climate bands with the terrain cover.
    const double Latitude = (SouthY - Position.Y) / (SouthY - NorthY);
    const double Altitude = (Position.Z - TerrainBaseZ) * .01;
    return {
        1. - SurvivalClimate::Smooth(.114, .316, Latitude),
        FMath::Max(SurvivalClimate::Smooth(.82, .95, Latitude),
            SurvivalClimate::Smooth(155., 222., Altitude) * SurvivalClimate::Smooth(.68, .88, Latitude))
    };
}

SurvivalClimate::FWeather ASurvivalWorldState::WeatherAt(const FVector& Position) const
{
    using namespace SurvivalClimate;
    if (WeatherPreview != INDEX_NONE)
    {
        const auto Kind = static_cast<EWeather>(WeatherPreview);
        return {Kind == EWeather::Rain ? 1. : 0., Kind == EWeather::Snow ? 1. : 0.,
            Kind == EWeather::Dust ? 1. : 0., Kind == EWeather::Fog ? 1. : 0.};
    }
    const double Altitude = (Position.Z - TerrainBaseZ) * .01;
    const double MistSuitability = 1. - .8 * Smooth(55., 155., Altitude);
    return Weather(GetCalendarMinute(), RegionAt(Position), WeatherSeed, MistSuitability);
}

double ASurvivalWorldState::SolarExposure(const FVector& Position) const
{
    const double Elevation = SunElevation(GetCalendarMinute(), RegionAt(Position));
    return FMath::Max(0., Elevation) * (1. - .78 * WeatherAt(Position).CloudCover()) *
        (bHordeEclipse ? .05 : 1.);
}

double ASurvivalWorldState::GetAmbientTemperature(const FVector& Position) const
{
    using namespace SurvivalClimate;
    const double Minute = GetCalendarMinute();
    const auto Region = RegionAt(Position);
    constexpr double SeasonalOffset[] = {0., -8., 2., 9.};
    return 13. + 15. * Region.Desert - 17. * Region.Arctic + SeasonalOffset[static_cast<int>(Season(Minute))]
        + 8. * FMath::Cos(FMath::DegreesToRadians((Minute / 60. - 14.) * 15.))
        - 4. * WeatherAt(Position).CloudCover();
}

// Texture the visible hemisphere with a directional light. Only rebuild at a phase
// boundary (about every 16 real minutes), or when an eclipse begins or ends.
void ASurvivalWorldState::UpdateMoonDisc(const FVector& Eye, double Angle, double Phase, double Cover)
{
    if (!MoonDisc) return;
    constexpr int32 Frames = 64;
    constexpr int32 Size = 96;
    constexpr double Distance = 900000.;
    const int32 Frame = bHordeEclipse ? Frames : FMath::RoundToInt(Phase * Frames) % Frames;
    const FVector Direction = -FRotator(-Angle, -35., 0.).Vector();
    const bool Visible = Direction.Z > .012 && Cover < .86 && Frame != Frames / 2;
    MoonDisc->SetVisibility(Visible);
    if (!Visible) return;

    MoonDisc->SetWorldLocation(Eye + Direction * Distance);
    MoonDisc->SetWorldScale3D(FVector(145.));
    if (LastMoonFrame == Frame) return;
    TArray64<uint8> Pixels;
    Pixels.SetNumZeroed(Size * Size * 4);
    const double Orbit = 2. * SurvivalClimate::Pi * Frame / Frames;
    for (int32 Y = 0; Y < Size; ++Y)
    {
        for (int32 X = 0; X < Size; ++X)
        {
            const double U = (X + .5 - Size * .5) / (Size * .47);
            const double V = (Y + .5 - Size * .5) / (Size * .47);
            const double R2 = U * U + V * V;
            if (R2 > 1.) continue;
            const double Nz = FMath::Sqrt(1. - R2);
            const double Lit = Nz * FMath::Cos(Orbit) - U * FMath::Sin(Orbit);
            if (!bHordeEclipse && Lit <= 0.) continue;
            const double Tone = .65 + .35 * FMath::Max(0., Lit);
            const FColor Color = bHordeEclipse
                ? (R2 > .78 ? FColor(252, 216, 162) : FColor(12, 11, 18))
                : FColor(uint8(217 * Tone), uint8(226 * Tone), uint8(240 * Tone));
            FMemory::Memcpy(Pixels.GetData() + 4 * (Y * Size + X), &Color, sizeof(FColor));
        }
    }
    if (auto* Texture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8, NAME_None, Pixels))
    {
        Texture->UpdateResource();
        MoonDisc->SetSprite(Texture);
        LastMoonFrame = Frame;
    }
}

void ASurvivalWorldState::UpdateSky(const FVector& Focus)
{
    using namespace SurvivalClimate;
    if (!Sun.IsValid() || !Moon.IsValid()) FindSkyLights();
    const double Minute = GetCalendarMinute();
    const double SunAngle = SolarAngle(Minute, RegionAt(Focus));
    const double Elevation = FMath::Sin(FMath::DegreesToRadians(SunAngle));
    const auto Weather = WeatherAt(Focus);
    CloudCover = FMath::FInterpTo(CloudCover, static_cast<float>(Weather.CloudCover()), SkyUpdateInterval, .5f);
    if (CloudMaterial)
    {
        CloudMaterial->SetScalarParameterValue(TEXT("Layout_GlobalCoverage"), -.12f + .32f * CloudCover);
        CloudMaterial->SetScalarParameterValue(TEXT("Storm_Clouds"), CloudCover);
    }
    const double Shade = 1. - .78 * CloudCover;
    const auto UpdateLight = [](ADirectionalLight* Actor, double Pitch, double Intensity)
    {
        if (!Actor) return;
        Actor->SetActorRotation(FRotator(Pitch, -35., 0.));
        if (auto* Light = Actor->FindComponentByClass<UDirectionalLightComponent>())
            Light->SetIntensity(static_cast<float>(Intensity));
    };
    UpdateLight(Sun.Get(), -SunAngle, SunIntensity * FMath::Clamp(Elevation * 2., 0., 1.) * Shade *
        (bHordeEclipse ? .05 : 1.));

    const double Phase = MoonPhase(Minute);
    // The full moon crosses opposite the sun. Toward the new moon it rises nearer the sun.
    const double MoonAngle = SunAngle + 180. - Phase * 360.;
    const double MoonAboveHorizon = FMath::Max(0., FMath::Sin(FMath::DegreesToRadians(MoonAngle)));
    const double Illumination = MoonIllumination(Minute);
    const double Night = 1. - Smooth(-.10, .12, Elevation);
    // A small moonlight floor keeps open ground legible during the darkest nights.
    const double MoonBrightness = Night * (.10 + .90 * Illumination * MoonAboveHorizon) *
        FMath::Max(.45, Shade) * (bHordeEclipse ? .6 : 1.);
    const double MoonPitch = MoonAboveHorizon > .10 ? -MoonAngle : -12.;
    UpdateLight(Moon.Get(), MoonPitch, MoonIntensity * MoonBrightness);
    if (auto* Light = Moon.IsValid() ? Moon->FindComponentByClass<UDirectionalLightComponent>() : nullptr)
    {
        Light->SetAtmosphereSunDiskColorScale(FLinearColor::Black);
    }
    if (auto* Light = Sun.IsValid() ? Sun->FindComponentByClass<UDirectionalLightComponent>() : nullptr)
    {
        Light->SetAtmosphereSunDiskColorScale(bHordeEclipse ? FLinearColor(.06f, .04f, .03f) : FLinearColor::White);
    }

    // A horde that begins after sunset shows the eclipse in the night sky.
    const double EclipseAngle = Elevation >= 0. ? SunAngle : SunAngle + 180.;
    UpdateMoonDisc(Focus, bHordeEclipse ? EclipseAngle : MoonAngle, Phase, CloudCover);

    if (!WeatherFog) return;
    // Give low sun enough clear-air scattering for crown shadows to break up the light.
    const double Daylight = Smooth(.015,.20,Elevation) * (bHordeEclipse ? .05 : 1.);
    const double Haze = Daylight*(.006+.011*(1.-Smooth(.25,.78,Elevation)))*(1.-CloudCover);
    const float TargetDensity = static_cast<float>(.002 + Haze + .045 * Weather.Rain + .12 * Weather.Snow
        + .31 * Weather.Dust + .21 * Weather.Fog);
    const FLinearColor Neutral(.43f, .49f, .55f);
    const FLinearColor Dust(.52f, .32f, .18f);
    const FLinearColor Snow(.57f, .65f, .72f);
    const auto Tint = FLinearColor::LerpUsingHSV(
        FLinearColor::LerpUsingHSV(Neutral, Snow, static_cast<float>(Weather.Snow)),
        Dust, static_cast<float>(Weather.Dust));
    const float Brightness = static_cast<float>(.035 + .72 * FMath::Max(0., Elevation) *
        (bHordeEclipse ? .12 : 1.) + .20 * MoonBrightness);
    FogDensity = FMath::FInterpTo(FogDensity, TargetDensity, SkyUpdateInterval, 1.5f);
    FogColor = FMath::Lerp(FogColor, Tint * Brightness, .30f);
    WeatherFog->SetActorLocation(FVector(0., 0., Focus.Z - 180.));
    auto* Component = WeatherFog->FindComponentByClass<UExponentialHeightFogComponent>();
    if (Component)
    {
        Component->SetFogDensity(FogDensity);
        Component->SetFogInscatteringColor(FogColor);
    }
}

void ASurvivalWorldState::BuildPrecipitation()
{
    const FLinearColor Colors[] = {{.52f, .63f, .72f}, {.79f, .87f, .96f}, {.54f, .33f, .19f}};
    ParticleTransforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), ParticleCount);
    Particles.SetNum(ParticleCount);
    FRandomStream Random(1723);
    for (FParticle& Particle : Particles)
    {
        Particle.Offset = FVector(Random.FRandRange(-ParticleRadius, ParticleRadius),
            Random.FRandRange(-ParticleRadius, ParticleRadius), Random.FRandRange(-180., ParticleHeight - 180.));
        Particle.Scale = Random.FRandRange(.6f, 1.45f);
    }
    for (int32 Kind = 0; Kind < UE_ARRAY_COUNT(Colors); ++Kind)
    {
        auto* Instances = NewObject<UInstancedStaticMeshComponent>(this);
        AddInstanceComponent(Instances);
        Instances->SetStaticMesh(Kind == 0 ? RainMesh.Get() : MoteMesh.Get());
        Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Instances->SetCanEverAffectNavigation(false);
        Instances->SetCastShadow(false);
        Instances->bAffectDistanceFieldLighting = false;
        Instances->SetVisibility(false);
        if (auto* Material = Instances->CreateDynamicMaterialInstance(0))
            Material->SetVectorParameterValue(TEXT("Color"), Colors[Kind]);
        Instances->RegisterComponent();
        Instances->AddInstances(ParticleTransforms, false, true, false);
        WeatherMeshes.Add(Instances);
    }
}

void ASurvivalWorldState::UpdatePrecipitation(float DeltaSeconds, const FVector& Eye,
    const SurvivalClimate::FWeather& Weather)
{
    const double Strengths[] = {Weather.Rain, Weather.Snow, Weather.Dust};
    int32 Kind = 0;
    for (int32 Index = 1; Index < UE_ARRAY_COUNT(Strengths); ++Index)
        if (Strengths[Index] > Strengths[Kind]) Kind = Index;
    SkyCheckTimer -= DeltaSeconds;
    if (Strengths[Kind] > .015 && SkyCheckTimer <= 0.f)
    {
        SkyCheckTimer = .20f;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(WeatherShelter));
        if (const auto* Controller = GetWorld()->GetFirstPlayerController())
            Query.AddIgnoredActor(Controller->GetPawn());
        bSheltered = GetWorld()->LineTraceTestByChannel(Eye, Eye + FVector(0, 0, 3000.), ECC_Visibility, Query);
    }
    const float Strength = bSheltered ? 0.f : static_cast<float>(Strengths[Kind]);
    PrecipitationAlpha = FMath::FInterpTo(PrecipitationAlpha, Strength, DeltaSeconds, 5.f);
    if (PrecipitationAlpha < .015f)
    {
        if (WeatherMeshes.IsValidIndex(LastParticleKind)) WeatherMeshes[LastParticleKind]->SetVisibility(false);
        LastParticleKind = INDEX_NONE;
        return;
    }
    if (WeatherMeshes.IsEmpty()) BuildPrecipitation();

    if (Strength > .015f && LastParticleKind != Kind)
    {
        if (WeatherMeshes.IsValidIndex(LastParticleKind)) WeatherMeshes[LastParticleKind]->SetVisibility(false);
        LastParticleKind = Kind;
    }
    if (LastParticleKind == INDEX_NONE) return;

    const FVector Drift[] = {{125., 65., -1250.}, {75., 32., -220.}, {1200., 240., -40.}};
    const FVector Dimensions[] = {{.0035, .0035, .24}, {.015, .015, .012}, {.018, .009, .009}};
    const FVector Flow = Drift[LastParticleKind];
    const double Gust = .8 + .2 * FMath::Sin(GetWorld()->GetTimeSeconds() * 1.2);
    const FQuat Rotation = FRotationMatrix::MakeFromZ(Flow).ToQuat();
    const FVector Extent(ParticleRadius, ParticleRadius, ParticleHeight * .5);
    const FVector Origin = Eye + FVector(0, 0, ParticleHeight * .5 - 180.);
    const auto Wrap = [](double Value, double HalfWidth)
    {
        const double Period = 2. * HalfWidth;
        double Offset = FMath::Fmod(Value + HalfWidth, Period);
        if (Offset < 0.) Offset += Period;
        return Offset - HalfWidth;
    };
    const int32 Active = FMath::RoundToInt(PrecipitationAlpha * ParticleCount);
    for (int32 Index = 0; Index < ParticleCount; ++Index)
    {
        FParticle& Particle = Particles[Index];
        const FVector Next = Particle.Offset + (bParticlesInitialized ? Flow * (DeltaSeconds * Particle.Scale * Gust) - Origin
            : FVector(0, 0, -(ParticleHeight * .5 - 180.)));
        Particle.Offset = Origin + FVector(Wrap(Next.X, Extent.X), Wrap(Next.Y, Extent.Y), Wrap(Next.Z, Extent.Z));
        const float Scale = Index < Active && FVector::DistSquared(Particle.Offset, Eye) > FMath::Square(55.) ? Particle.Scale : 0.f;
        ParticleTransforms[Index] = FTransform(Rotation, Particle.Offset, Dimensions[LastParticleKind] * Scale);
    }
    bParticlesInitialized = true;
    auto* Instances = WeatherMeshes[LastParticleKind].Get();
    Instances->BatchUpdateInstancesTransforms(0, ParticleTransforms, true, true, true);
    Instances->SetVisibility(true);
}

void ASurvivalWorldState::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GetNetMode() == NM_DedicatedServer) return;
    const auto* Controller = GetWorld()->GetFirstPlayerController();
    if (!Controller || !Controller->IsLocalController() || !Controller->GetPawn()) return;

    FVector Eye;
    FRotator View;
    Controller->GetPlayerViewPoint(Eye, View);
    const FVector Focus = Controller->GetPawn()->GetActorLocation();
    SkyUpdateTimer += DeltaSeconds;
    if (SkyUpdateTimer >= SkyUpdateInterval)
    {
        SkyUpdateTimer = 0.f;
        UpdateSky(Focus);
    }
    UpdatePrecipitation(DeltaSeconds, Eye, WeatherAt(Focus));
}

void ASurvivalWorldState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ASurvivalWorldState, Clock);
    DOREPLIFETIME(ASurvivalWorldState, WeatherSeed);
    DOREPLIFETIME(ASurvivalWorldState, WeatherPreview);
    DOREPLIFETIME(ASurvivalWorldState, bHordeEclipse);
}
