#include "SurvivalCharacter.h"

#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/SceneComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "SurvivalZombie.h"

namespace
{
constexpr double CombatWindow = 4.;
constexpr double AwarenessRange = 5000.;
constexpr double ApproachRange = 1050.;
}

float ASurvivalCharacter::CurrentStress() const
{
    if (HasAuthority() && !IsLocallyControlled())
    {
        const bool bFresh = GetWorld()->GetTimeSeconds() - LastFearReport < 1.25;
        return SurvivalFear::Stress(HealthPoints, 100.f, 100.f, false, OxygenPercent) +
            (bFresh ? ReportedStress * .01f : 0.f);
    }
    return SurvivalFear::Stress(HealthPoints, Vitals.Hunger, Vitals.Thirst, WaterIllness > 0, OxygenPercent, Pharmacology.hungerThreshold());
}

void ASurvivalCharacter::RecordEnemyContact(ASurvivalZombie* Enemy)
{
    RecentEnemyContacts.Add(Enemy, GetWorld()->GetTimeSeconds());
}

SurvivalFear::FThreat ASurvivalCharacter::ObserveThreats(double Now) const
{
    SurvivalFear::FThreat Threat;
    FVector Eyes;
    FRotator Facing;
    GetActorEyesViewPoint(Eyes, Facing);
    TArray<FOverlapResult> Nearby;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SurvivorFear), false, this);
    GetWorld()->OverlapMultiByObjectType(Nearby, GetActorLocation(), FQuat::Identity,
        FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(AwarenessRange), Query);
    TSet<ASurvivalZombie*> Enemies;
    for (const FOverlapResult& Result : Nearby)
    {
        if (auto* Enemy = Cast<ASurvivalZombie>(Result.GetActor()); IsValid(Enemy))
        {
            Enemies.Add(Enemy);
            Query.AddIgnoredActor(Enemy);
        }
    }

    uint32 Directions = 0;
    const FVector Forward = Facing.Vector();
    for (const ASurvivalZombie* Enemy : Enemies)
    {
        const FVector Delta = Enemy->GetActorLocation() - GetActorLocation();
        const FVector EyeRay = Enemy->GetPawnViewLocation() - Eyes;
        const bool bInView = FVector::DotProduct(Forward, EyeRay.GetSafeNormal()) > .50;
        const bool bClosing = Enemy->IsPursuing(*this, Now) && FMath::Abs(Delta.Z) < 145. &&
            Delta.SizeSquared2D() <= FMath::Square(ApproachRange);
        if (!bInView && !bClosing) continue;
        if (bInView && !GetWorld()->LineTraceTestByChannel(Eyes, Eyes + EyeRay, ECC_Visibility, Query))
            ++Threat.Visible;
        if (!bClosing || GetWorld()->LineTraceTestByChannel(GetActorLocation(), Enemy->GetActorLocation(), ECC_Visibility, Query))
            continue;
        ++Threat.Closing;
        const int32 Sector = FMath::RoundToInt(Delta.Rotation().Yaw / 45.) & 7;
        // Count separated approach directions. A crowd coming through one doorway is one front.
        Directions |= 1u << Sector;
        const uint32 Opposite = (1u << ((Sector + 3) & 7)) | (1u << ((Sector + 4) & 7)) | (1u << ((Sector + 5) & 7));
        Threat.Surrounded |= (Directions & Opposite) != 0;
        if (Threat.Visible >= 8 && Threat.Closing >= 3 && Threat.Surrounded) break;
    }
    Threat.Surrounded &= Threat.Closing >= 3;
    return Threat;
}

void ASurvivalCharacter::ServerReportFearInputs_Implementation(uint8 Shots, uint8 Targets, uint8 VitalStress, uint8 Fatigue)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (HealthPoints <= 0 || Now - LastFearReport < .25) return;
    LastFearReport = Now;
    ReportedShots = FMath::Min<uint8>(7, Shots);
    ReportedTargets = FMath::Min<uint8>(4, Targets);
    ReportedStress = FMath::Min<uint8>(120, VitalStress);
    ReportedFatigue = FMath::Min<uint8>(100, Fatigue);
}

void ASurvivalCharacter::UpdateFear(float DeltaSeconds)
{
    if ((!HasAuthority() && !IsLocallyControlled()) || HealthPoints <= 0) return;
    FearSampleTime += DeltaSeconds;
    if (FearSampleTime < .5f) return;
    const float Elapsed = FearSampleTime;
    FearSampleTime = 0.f;
    const double Now = GetWorld()->GetTimeSeconds();
    RecentGunshots.RemoveAll([Now](double When) { return Now - When > CombatWindow; });
    // Keep the weak key for the full window even if that hit killed the enemy.
    for (auto It = RecentEnemyContacts.CreateIterator(); It; ++It)
        if (Now - It.Value() > CombatWindow) It.RemoveCurrent();

    int32 Shots = RecentGunshots.Num();
    int32 Targets = RecentEnemyContacts.Num();
    float StressLoad = CurrentStress();
    float Fatigue = IsLocallyControlled() ? SurvivalFear::Deficit(Vitals.Stamina, 35.f) : 0.f;
    if (!HasAuthority())
    {
        // Weapon input and a number of consumables currently run on the owning player.
        // Report bounded recent activity, never a client-computed fear score.
        StressLoad = SurvivalFear::Stress(100.f, Vitals.Hunger, Vitals.Thirst, WaterIllness > 0, 100.f, Pharmacology.hungerThreshold());
        if (Shots || Targets || StressLoad > 0.f || Fatigue > 0.f)
            ServerReportFearInputs(FMath::Min(Shots, 7), FMath::Min(Targets, 4),
                FMath::RoundToInt(100.f * StressLoad), FMath::RoundToInt(100.f * Fatigue));
        return;
    }

    const auto Threat = ObserveThreats(Now);
    if (Threat.Visible >= 2) LastCrowdSeen = Now;
    if (Now - LastFearReport < 1.25)
    {
        Shots = FMath::Max<int32>(Shots, ReportedShots);
        Targets = FMath::Max<int32>(Targets, ReportedTargets);
        Fatigue = FMath::Max(Fatigue, ReportedFatigue * .01f);
    }
    FearState.Advance(Elapsed, Threat, StressLoad, Fatigue, Shots, Targets,
        Now - LastEnemyStrike <= CombatWindow, Now - LastCrowdSeen <= CombatWindow);
    if (Pharmacology.active(SurvivalPharma::Effect::Cigarettes))
        FearState.Value=FMath::Max(0.f,FearState.Value-.35f*Elapsed);
    if (Pharmacology.active(SurvivalPharma::Effect::Beer)) FearState.Value=FMath::Max(0.f,FearState.Value-.24f*Elapsed);
    FearPercent = FMath::RoundToInt(FearState.Value);
}

FRotator ASurvivalCharacter::WeaponSway() const
{
    const auto Held = GetHotbarItem(ActiveHotbarSlot);
    const float Scale = SurvivalFear::Handling(FearPercent)+Pharmacology.handlingPenalty();
    if (Scale <= 0.f || HealthPoints <= 0 || bBuildMode || bInventoryOpen || FitModel != INDEX_NONE ||
        (!IsWeaponItem(Held) && !IsModernTool(Held) && Held != ESurvivalItem::StoneSpear && Held != ESurvivalItem::StoneAxe))
        return FRotator::ZeroRotator;
    const double T = GetWorld()->GetTimeSeconds();
    double ReloadDip = 0.;
    if (IsReloading() || IsRifleReloading())
    {
        const double End = IsReloading() ? ReloadCompleteAt : RifleReloadAt;
        const double Duration = IsReloading() ? SidearmReloadDuration : RifleReloadDuration;
        const double Phase = FMath::Clamp(1. - (End - T) / FMath::Max(Duration, .001), 0., 1.);
        // A brief dip and correction halfway through the clip, fading out before the weapon is ready.
        ReloadDip = FMath::Square(FMath::Sin(PI * Phase)) * FMath::Sin(3. * PI * Phase);
    }
    return FRotator(Scale * (.82 * FMath::Sin(3.1 * T) + .22 * FMath::Sin(18.4 * T) + 2.1 * ReloadDip),
        Scale * (1.12 * FMath::Sin(2.3 * T) + .28 * FMath::Sin(15.7 * T)),
        Scale * (1.4 * FMath::Sin(2.9 * T) + 3. * ReloadDip));
}

FVector ASurvivalCharacter::WeaponAimDirection() const
{
    return GetAimCamera().GetComponentQuat().RotateVector(WeaponSway().Vector());
}

bool ASurvivalCharacter::FindWeaponHit(double Reach, FHitResult& Hit) const
{
    const FVector Start = GetAimCamera().GetComponentLocation();
    const double Distance = Reach + FVector::Dist(Start, FirstPersonCamera->GetComponentLocation());
    return GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + WeaponAimDirection() * Distance,
        ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(SurvivalWeaponAim), false, this));
}
