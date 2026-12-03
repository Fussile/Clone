#include "SurvivalAcoustics.h"
#include "SurvivalWorldState.h"
#include "SurvivalArsenal.h"
#include "SurvivalPlayerController.h"
#include "WaterBodyRiverActor.h"
#include "CollisionQueryParams.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LandscapeProxy.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

namespace
{
    constexpr uint8 ShotBase=16, ActionBase=64;
    // Arsenal model order. The supplied .45 and 5.56 recordings anchor the sidearm and HK416.
    constexpr const TCHAR* GunStems[]={TEXT("Pistol"),TEXT("Sniper"),TEXT("Makarov"),TEXT("Python"),TEXT("ScrapRifle"),
        TEXT("AK12"),TEXT("Rifle"),TEXT("MP7"),TEXT("Scorpion"),TEXT("DesertEagle"),TEXT("PumpShotgun")};
    const FName EventStems[]={
#define SURVIVAL_SOUND(Name, Stem) TEXT(#Stem),
#include "SurvivalSoundEvents.inl"
#undef SURVIVAL_SOUND
    };
    static_assert(UE_ARRAY_COUNT(EventStems)==static_cast<int>(ESurvivalSound::Count));
}

USurvivalAcoustics::USurvivalAcoustics()
{
    PrimaryComponentTick.bCanEverTick=true;
    SetIsReplicatedByDefault(true);
}

void USurvivalAcoustics::BeginPlay()
{
    Super::BeginPlay();
    if (GetWorld()->GetNetMode()==NM_DedicatedServer) return;
    for (const TCHAR* Name : {TEXT("PistolRoom"),TEXT("PistolOpen"),TEXT("RifleRoom"),TEXT("RifleOpen"),
        TEXT("ReloadRelease"),TEXT("ReloadSeat"),TEXT("ReloadAction"),TEXT("ReloadLatch"),TEXT("Birds"),TEXT("Night"),TEXT("Rain"),
        TEXT("RoomTone"),TEXT("Wind"),TEXT("Gust"),TEXT("Brook"),TEXT("StepGrass1"),TEXT("StepGrass2"),TEXT("StepSnow1"),TEXT("StepSnow2"),TEXT("StepHard1"),TEXT("StepHard2")})
    {
        const FString Path=FString::Printf(TEXT("/Game/Audio/Crossroads/%s.%s"),Name,Name);
        if (auto* Sound=LoadObject<USoundWave>(nullptr,*Path)) Sounds.Add(FName(Name),Sound);
    }
    auto Attenuation=[&](float Range)
    {
        auto* A=NewObject<USoundAttenuation>(this);
        auto& S=A->Attenuation;
        S.AttenuationShapeExtents.X=130.f;
        S.FalloffDistance=Range;
        S.bEnableOcclusion=true;
        S.OcclusionTraceChannel=ECC_Visibility;
        S.OcclusionLowPassFilterFrequency=1450.f;
        S.OcclusionVolumeAttenuation=.38f;
        return A;
    };
    NearSound=Attenuation(2000); FarSound=Attenuation(28000);
}

UAudioComponent* USurvivalAcoustics::Emit(FName Name,FVector At,float Volume,float Pitch,USoundAttenuation* A)
{
    if (Volume<=.0001f) return nullptr;
    auto& Wave=Sounds.FindOrAdd(Name);
    if (!Wave)
    {
        const FString Stem=Name.ToString();
        const FString Path=FString::Printf(TEXT("/Game/Audio/Crossroads/%s.%s"),*Stem,*Stem);
        Wave=LoadObject<USoundWave>(nullptr,*Path);
    }
    return Wave ? UGameplayStatics::SpawnSoundAtLocation(this,Wave.Get(),At,FRotator::ZeroRotator,Volume,Pitch,0.f,A) : nullptr;
}

void USurvivalAcoustics::UpdateRoom()
{
    FVector P=GetOwner()->GetActorLocation()+FVector(0,0,45);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(RoomProbe),false,GetOwner());
    double Walls=0;
    for (FVector Axis : {FVector::ForwardVector,-FVector::ForwardVector,FVector::RightVector,-FVector::RightVector})
    {
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit,P,P+Axis*1400,ECC_Visibility,Q))
            Walls+=1.-.5*Hit.Time;
    }
    bool Roof=GetWorld()->LineTraceTestByChannel(P,P+FVector(0,0,6000),ECC_Visibility,Q);
    Room=FMath::Clamp(float((Roof?.58:0.)+Walls*.125),0.f,1.f);
}

void USurvivalAcoustics::Play(uint8 Id,float Gain)
{
    const FVector At=GetOwner()->GetActorLocation()+FVector(0,0,46);
    if (Id>=ShotBase && Id<ShotBase+UE_ARRAY_COUNT(GunStems))
    {
        UpdateRoom();
        const FString Stem=GunStems[Id-ShotBase];
        const float Pitch=FMath::FRandRange(.976f,1.024f);
        Emit(FName(*(Stem+TEXT("Open"))),At,Gain*(1-Room),Pitch,FarSound);
        Emit(FName(*(Stem+TEXT("Room"))),At,Gain*Room,Pitch,FarSound);
    }
    else if (Id>=ActionBase && Id<ActionBase+UE_ARRAY_COUNT(EventStems))
        Listen(static_cast<ESurvivalSound>(Id-ActionBase),At,Gain);
    else if (Id>=2 && Id<=5)
    {
        static const FName Names[]={TEXT("ReloadRelease"),TEXT("ReloadSeat"),TEXT("ReloadAction"),TEXT("ReloadLatch")};
        Handling=Emit(Names[Id-2],At,.34f,Gain,NearSound);
    }
}
void USurvivalAcoustics::Cue(uint8 Id,float Gain)
{
    auto* Pawn=Cast<APawn>(GetOwner());
    if (Pawn && Pawn->IsLocallyControlled() && GetWorld()->GetNetMode()!=NM_DedicatedServer) Play(Id,Gain);
    if (GetOwner()->HasAuthority()) MulticastCue(Id,Gain);
    else if (Pawn && Pawn->IsLocallyControlled()) ServerCue(Id,Gain);
}
void USurvivalAcoustics::ServerCue_Implementation(uint8 Id,float Gain)
{
    if (((Id>=2 && Id<=5) || (Id>=ShotBase && Id<ShotBase+UE_ARRAY_COUNT(GunStems)) ||
        (Id>=ActionBase && Id<ActionBase+UE_ARRAY_COUNT(EventStems))) && FMath::IsFinite(Gain)) MulticastCue(Id,FMath::Clamp(Gain,.1f,4.f));
}
void USurvivalAcoustics::MulticastCue_Implementation(uint8 Id,float Gain)
{
    if (GetWorld()->GetNetMode()!=NM_DedicatedServer && !CastChecked<APawn>(GetOwner())->IsLocallyControlled()) Play(Id,Gain);
}
void USurvivalAcoustics::Shot(int32 Model,bool Suppressed)
{
    if (Model < 0 || Model >= UE_ARRAY_COUNT(Arsenal) || IsFieldWeapon(Arsenal[Model].Family)) return;
    // The five field weapons between the automatic and service guns have their own cues.
    if (Model >= DesertEagleModel) Model -= DesertEagleModel - 9;
    if (Model>=0 && Model<UE_ARRAY_COUNT(GunStems)) Cue(ShotBase+Model,Suppressed?.25f:1.f);
}

void USurvivalAcoustics::Landing(const FHitResult& Floor)
{
    if (!Floor.bBlockingHit) return;
    if (const auto* State=GetWorld()->GetGameState<ASurvivalWorldState>())
        if (State->SnowAt(Floor.ImpactPoint)>1 && State->IsSnowExposed(Floor.ImpactPoint,GetOwner()))
        {
            Action(ESurvivalSound::LandSnow);
            return;
        }
    Action(Cast<ALandscapeProxy>(Floor.GetActor()) ? ESurvivalSound::LandGrass : ESurvivalSound::LandHard);
}

void USurvivalAcoustics::Action(ESurvivalSound Sound)
{
    Cue(ActionBase+static_cast<uint8>(Sound),FMath::FRandRange(.94f,1.05f));
}

void USurvivalAcoustics::Listen(ESurvivalSound Sound,const FVector& At,float Pitch)
{
    const int32 Index=static_cast<int32>(Sound);
    if (Index<UE_ARRAY_COUNT(EventStems))
        Emit(EventStems[Index],At,.48f,Pitch,
            Sound == ESurvivalSound::RaiderBolt || Sound == ESurvivalSound::RaiderPistol ? FarSound : NearSound);
}

void USurvivalAcoustics::WorldEvent(AActor* Source,ESurvivalSound Sound,const FVector& At,float Pitch)
{
    if (!Source || !Source->HasAuthority()) return;
    const double Range = Sound == ESurvivalSound::RaiderBolt || Sound == ESurvivalSound::RaiderPistol ? 28000. : 2400.;
    Pitch*=FMath::FRandRange(.94f,1.05f);
    for (auto It=Source->GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        auto* PC=Cast<ASurvivalPlayerController>(It->Get());
        if (PC && PC->GetPawn() && FVector::DistSquared(PC->GetPawn()->GetActorLocation(),At)<FMath::Square(Range))
            PC->ClientSpatialSound(static_cast<uint8>(Sound),At,Pitch);
    }
}

void USurvivalAcoustics::Reload(float Progress,float Duration,bool Rifle,bool MagazineTrack)
{
    if (Progress<0)
    {
        if (NextCue && IsValid(Handling)) Handling->FadeOut(.035f,0.f);
        NextCue=0;
        return;
    }
    // AK12 magazine key times from Tools/firearm_actions.py, normalized to its take.
    const float Fractions[]={MagazineTrack?.465f/1.83f:.11f, MagazineTrack?1.265f/1.83f:.51f,
        MagazineTrack?1.625f/1.83f:.77f,1.f};
    const float Seconds[]={.50f,.36f,MagazineTrack?.195f:.70f};
    while (NextCue<3 && Progress>=Fractions[NextCue])
    {
        const float Window=Duration*(Fractions[NextCue+1]-Progress);
        // The long action sound belongs to rifles. Handguns use just the short handling transients.
        if (Progress<Fractions[NextCue+1] && (Rifle || NextCue<2))
            Cue(MagazineTrack && NextCue==2 ? 5 : 2+NextCue,FMath::Clamp(Seconds[NextCue]/FMath::Max(.06f,Window),Rifle?1.f:1.18f,4.f));
        ++NextCue;
    }
}

void USurvivalAcoustics::TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Dt,Type,Fn);
    if (GetWorld()->GetNetMode()==NM_DedicatedServer) return;
    auto* Pawn=CastChecked<ACharacter>(GetOwner());
    auto* State=GetWorld()->GetGameState<ASurvivalWorldState>();
    const FVector At=Pawn->GetActorLocation();
    ProbeTimer-=Dt;
    if (ProbeTimer<=0)
    {
        ProbeTimer=.35f;
        if (Pawn->IsLocallyControlled()) UpdateRoom();
        if (State && Pawn->IsLocallyControlled())
        {
            const auto Weather=State->WeatherAt(At);
            const bool Day=SurvivalClimate::SolarAngle(State->GetCalendarMinute())<180.;
            const bool Winter=SurvivalClimate::Season(State->GetCalendarMinute())==SurvivalClimate::ESeason::Winter;
            auto Layer=[&](FName Name,float Gain)
            {
                auto& Loop=Loops.FindOrAdd(Name);
                if (!Loop && Gain>.001f && Sounds.Contains(Name))
                    Loop=UGameplayStatics::SpawnSound2D(this,Sounds[Name],.001f,1,0,nullptr,false,false);
                if (Loop) Loop->AdjustVolume(.32f,FMath::Max(.0001f,Gain));
            };
            const float Speed=State->LocalWindSpeed();
            const float Breeze=FMath::GetMappedRangeValueClamped(FVector2D(0,330),FVector2D(0,.20),Speed);
            const float Gust=FMath::GetMappedRangeValueClamped(FVector2D(140,570),FVector2D(0,.38),Speed);
            Layer(TEXT("Wind"),Breeze*(1.f-.75f*Room));
            Layer(TEXT("Gust"),Gust*(1.f-.88f*Room));
            // Probe around the listener so a river becomes audible from its bank.
            WaterProbeTimer-=.35f;
            if (WaterProbeTimer<=0.f)
            {
                WaterProbeTimer=1.4f;
                RiverLevel=0.f;
                for (FVector Offset:{FVector::ZeroVector,FVector(950,0,0),FVector(-950,0,0),FVector(0,950,0),FVector(0,-950,0)})
                {
                    TArray<FHitResult> Hits;
                    const FVector Sample=At+Offset;
                    GetWorld()->LineTraceMultiByChannel(Hits,Sample+FVector(0,0,250),Sample-FVector(0,0,650),
                        ECC_GameTraceChannel3,FCollisionQueryParams(SCENE_QUERY_STAT(RiverAudio),false,Pawn));
                    for (const auto& H:Hits)
                        if (Cast<AWaterBodyRiver>(H.GetActor()))
                            RiverLevel=FMath::Max(RiverLevel,Offset.IsZero()?.18f:.095f);
                }
            }
            Layer(TEXT("Brook"),RiverLevel*(1.f-.87f*Room));
            Layer(TEXT("RoomTone"),.13f*Room);
            Layer(TEXT("Birds"),Day && !Winter ? .15f*(1-Room)*(1-Weather.Rain):0);
            Layer(TEXT("Night"),!Day && !Winter ? .14f*(1-Room)*(1-Weather.Rain):0);
            Layer(TEXT("Rain"),Weather.Rain*.30f*(1-.85f*Room));
        }
    }
    if (!Pawn->GetCharacterMovement()->IsMovingOnGround()) { StepDistance=0; return; }
    StepDistance+=Pawn->GetVelocity().Size2D()*Dt;
    if (StepDistance<155) return;
    StepDistance=FMath::Fmod(StepDistance,155.f);
    FHitResult Floor;
    if (!GetWorld()->LineTraceSingleByChannel(Floor,At,At-FVector(0,0,200),ECC_Visibility,
        FCollisionQueryParams(SCENE_QUERY_STAT(Footfall),false,Pawn))) return;
    const bool Snow=State && State->SnowAt(Floor.ImpactPoint)>1 && State->IsSnowExposed(Floor.ImpactPoint,Pawn);
    const TCHAR* Surface=Snow?TEXT("Snow"):Cast<ALandscapeProxy>(Floor.GetActor())?TEXT("Grass"):TEXT("Hard");
    Emit(FName(*FString::Printf(TEXT("Step%s%d"),Surface,1+(Step++%2))),Floor.ImpactPoint,.34f,FMath::FRandRange(.93f,1.07f),NearSound);
}
void USurvivalAcoustics::EndPlay(const EEndPlayReason::Type Reason)
{
    for (auto& Pair:Loops) if (Pair.Value) Pair.Value->Stop();
    if (IsValid(Handling)) Handling->Stop();
    Super::EndPlay(Reason);
}
