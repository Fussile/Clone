#include "SurvivalPlayerController.h"
#include "SurvivalAcoustics.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "SurvivalGameMode.h"
#include "SurvivalWorldState.h"

void ASurvivalPlayerController::SetTimeOfDay(float Hour)
{
#if !UE_BUILD_SHIPPING
    ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    if (Mode && Mode->SetTimeOfDay(Hour))
    {
        const int32 Minute = Mode->GetWorldMinutes();
        ClientMessage(FString::Printf(TEXT("Day %d, %02d:%02d"), Minute / 1440 + 1, (Minute / 60) % 24, Minute % 60));
    }
    else
    {
        ClientMessage(TEXT("SetTimeOfDay requires a host and an hour from 0 up to 24, for example SetTimeOfDay 21.5."));
    }
#endif
}

void ASurvivalPlayerController::SetSurvivalDay(int32 Day)
{
#if !UE_BUILD_SHIPPING
    auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    if (Mode && Mode->SetSurvivalDay(Day))
        ClientMessage(FString::Printf(TEXT("Calendar set to day %d."), Day));
    else
        ClientMessage(TEXT("SetSurvivalDay requires the host and a positive calendar day."));
#endif
}

void ASurvivalPlayerController::SetSeason(const FString& Season)
{
#if !UE_BUILD_SHIPPING
    const TCHAR* Names[] = {TEXT("Fall"), TEXT("Winter"), TEXT("Spring"), TEXT("Summer")};
    if (auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
    {
        const int32 Minute = Mode->GetWorldMinutes();
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
        {
            if (!Season.Equals(Names[Index], ESearchCase::IgnoreCase)) continue;
            const int32 Day = SurvivalClimate::DayInSeason(Minute, static_cast<SurvivalClimate::ESeason>(Index));
            if (Mode->SetSurvivalDay(Day))
                ClientMessage(FString::Printf(TEXT("Season set to %s."), Names[Index]));
            return;
        }
    }
    ClientMessage(TEXT("SetSeason requires the host. Choose Fall, Winter, Spring, or Summer."));
#endif
}

void ASurvivalPlayerController::SetWeather(const FString& Weather)
{
#if !UE_BUILD_SHIPPING
    if (HasAuthority())
    {
        if (auto* State = GetWorld()->GetGameState<ASurvivalWorldState>())
        {
            const TCHAR* Options[] = {TEXT("Auto"), TEXT("Clear"), TEXT("Rain"), TEXT("Snow"), TEXT("Dust"), TEXT("Fog")};
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Options); ++Index)
            {
                if (!Weather.Equals(Options[Index], ESearchCase::IgnoreCase)) continue;
                State->PreviewWeather(Index - 1);
                ClientMessage(FString::Printf(TEXT("Weather set to %s."), Options[Index]));
                return;
            }
        }
    }
    ClientMessage(TEXT("SetWeather requires the host. Choose Auto, Clear, Rain, Snow, Dust, or Fog."));
#endif
}

void ASurvivalPlayerController::ShovelSnow()
{
#if !UE_BUILD_SHIPPING
    auto* State=GetWorld()->GetGameState<ASurvivalWorldState>();
    if (!HasAuthority() || !GetPawn() || !State)
    {
        ClientMessage(TEXT("ShovelSnow requires the host and a possessed player."));
        return;
    }
    FVector Eye;
    FRotator Rotation;
    GetPlayerViewPoint(Eye,Rotation);
    FHitResult Ground;
    const bool Hit=GetWorld()->LineTraceSingleByChannel(Ground,Eye,Eye+Rotation.Vector()*400.,ECC_Visibility,
        FCollisionQueryParams(SCENE_QUERY_STAT(ShovelGround),true,GetPawn()));
    const bool Cleared=Hit && Ground.ImpactNormal.Z>.65 && State->ClearSnowAt(Ground.ImpactPoint,GetPawn());
    if (Cleared) USurvivalAcoustics::WorldEvent(this, ESurvivalSound::Chop, Ground.ImpactPoint);
    ClientMessage(Cleared ? TEXT("Cleared snow.") : TEXT("Aim at exposed snow within four metres."));
#endif
}

void ASurvivalPlayerController::ClientSpatialSound_Implementation(uint8 Event,FVector_NetQuantize10 At,float Pitch)
{
    if (Event>=static_cast<uint8>(ESurvivalSound::Count) || !GetPawn()) return;
    if (auto* Audio=GetPawn()->FindComponentByClass<USurvivalAcoustics>())
        Audio->Listen(static_cast<ESurvivalSound>(Event),At,Pitch);
}
