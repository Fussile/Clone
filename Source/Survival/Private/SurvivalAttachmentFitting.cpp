#include "SurvivalCharacter.h"
#include "SurvivalAttachmentFits.h"
#include "SurvivalWeaponMods.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

namespace
{
FName FitKey(int32 Model,int32 Mod)
{
    const TCHAR* Asset=Model==0 ? TEXT("Sidearm") : Model==1 ? TEXT("Sniper") : Arsenal[Model].Asset;
    return FName(*FString::Printf(TEXT("%s.%s"),Asset,WeaponMods[Mod].Name));
}
#if WITH_EDITOR
bool HasArt(int32 Model,int32 Mod)
{
    return FirearmAccepts(Model,Mod) && Mod!=BurstTrigger && Mod!=AutoTrigger && (Mod<BowBinding || Mod==RailReflex || Mod==HoloSight || Mod==Foregrip || Mod==ExtendedTube);
}
#endif
}
FTransform ASurvivalCharacter::AttachmentOffset(int32 Model,int32 Mod) const
{
    if (FitModel==Model)
        if (const FTransform* Offset=FitDraft.Find(Mod)) return *Offset;
    const auto& Saved = GetDefault<USurvivalAttachmentFits>()->Offsets;
    const FName Key = FitKey(Model, Mod);
    if (WeaponMods[Mod].Slot == EWeaponMount::Optic && Mod != FactoryScope)
    {
        if (Mod == VariableScope)
        {
            if (const auto* Fit = Saved.Find(FName(*(Key.ToString() + TEXT(".Eyepiece"))))) return *Fit;
        }
        if (const auto* Fit = Saved.Find(FName(*(Key.ToString() + TEXT(".Window")))))
        {
            if (Mod != VariableScope) return *Fit;
            // The old socket faced the objective. Preserve the saved housing pose in the new socket frame.
            const FQuat Flip(FVector::UpVector, PI);
            return FTransform(Fit->GetRotation() * Flip, Fit->GetTranslation(), Fit->GetScale3D());
        }
        // Legacy fits include a cardinal roll that compensated for the importer axis guess.
        if (const auto* Old = Saved.Find(Key))
        {
            FRotator Rotation = Old->Rotator();
            Rotation.Roll -= 90. * FMath::RoundToInt(Rotation.Roll / 90.);
            return FTransform(Rotation, Old->GetTranslation());
        }
    }
    if (const FTransform* Offset = Saved.Find(Key)) return *Offset;
    return FTransform::Identity;
}
void ASurvivalCharacter::ToggleAttachmentFitting()
{
#if WITH_EDITOR
    if (FitModel!=INDEX_NONE)
    {
        FitModel=FitMod=INDEX_NONE;
        FitDraft.Reset();
    }
    else
    {
        const int32 Model=GetFirearmModel(Toolbelt[ActiveHotbarSlot].WeaponId);
        if (Model<0 || Model>=UE_ARRAY_COUNT(Arsenal) || IsFieldWeapon(Arsenal[Model].Family) ||
            bInventoryOpen || HasOpenContainer() || MountedBike || bBuildMode || HealthPoints<=0) return;
        FitModel=Model;
        FitMod=Model == PumpShotgunModel ? Foregrip : GripWrap;
        for (int32 I=0; I<WeaponModCount; ++I)
            if (HasArt(Model,I) && HasWeaponMod(Arsenal[Model].Family,I)) { FitMod=I; break; }
        FitStatus.Reset();
    }
    RefreshAttachments();
#endif
}
void ASurvivalCharacter::UpdateAttachmentFitting()
{
#if WITH_EDITOR
    if (FitModel==INDEX_NONE) return;
    if (bInventoryOpen || HasOpenContainer() || bBuildMode || MountedBike || HealthPoints<=0 ||
        GetFirearmModel(Toolbelt[ActiveHotbarSlot].WeaponId)!=FitModel)
    {
        ToggleAttachmentFitting(); return;
    }
    auto* PC=Cast<APlayerController>(Controller);
    if (!PC) return;
    auto Press=[PC](FKey Key){ return PC->WasInputKeyJustPressed(Key); };
    if (Press(EKeys::Enter))
    {
        auto* Settings=GetMutableDefault<USurvivalAttachmentFits>();
        const auto Original=Settings->Offsets;
        for (const auto& Pair : FitDraft)
        {
            FName Key=FitKey(FitModel,Pair.Key);
            if (WeaponMods[Pair.Key].Slot == EWeaponMount::Optic && Pair.Key != FactoryScope)
            {
                Settings->Offsets.Remove(Key);
                if (Pair.Key == VariableScope) Settings->Offsets.Remove(FName(*(Key.ToString() + TEXT(".Window"))));
                Key = FName(*(Key.ToString() + (Pair.Key == VariableScope ? TEXT(".Eyepiece") : TEXT(".Window"))));
            }
            if (Pair.Value.Equals(FTransform::Identity)) Settings->Offsets.Remove(Key);
            else Settings->Offsets.Add(Key,Pair.Value);
        }
        if (Settings->TryUpdateDefaultConfigFile(FString(),true))
        {
            FitStatus=TEXT("Saved to Config/DefaultGame.ini"); FitDraft.Reset();
        }
        else
        {
            Settings->Offsets=Original;
            FitStatus=TEXT("Save failed. Check write access to Config/DefaultGame.ini.");
        }
        return;
    }
    const int32 Cycle=int32(Press(EKeys::RightBracket))-int32(Press(EKeys::LeftBracket));
    if (Cycle)
    {
        do { FitMod=(FitMod+Cycle+WeaponModCount)%WeaponModCount; } while (!HasArt(FitModel,FitMod));
        RefreshAttachments(); return;
    }
    const FVector Step(int32(Press(EKeys::Equals))-int32(Press(EKeys::Hyphen)),
        int32(Press(EKeys::Right))-int32(Press(EKeys::Left)),int32(Press(EKeys::Up))-int32(Press(EKeys::Down)));
    const bool bReset=Press(EKeys::Home);
    if (!bReset && Step.IsZero()) return;
    FTransform Pose=AttachmentOffset(FitModel,FitMod);
    const bool Fine=PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift);
    if (bReset) Pose=FTransform::Identity;
    else if (PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::RightControl))
    {
        const double Angle=FMath::DegreesToRadians(Fine ? .25 : 2.5);
        const FQuat Delta=FQuat(FVector::UpVector,Angle*Step.Z)*FQuat(FVector::RightVector,Angle*Step.Y)*FQuat(FVector::ForwardVector,Angle*Step.X);
        Pose.SetRotation((Delta*Pose.GetRotation()).GetNormalized());
    }
    else Pose.AddToTranslation(Step*(Fine ? .1 : 1.));
    FitDraft.Add(FitMod,Pose); FitStatus=TEXT("Unsaved changes");
    RefreshAttachments();
#endif
}
FString ASurvivalCharacter::AttachmentFitSummary() const
{
    if (FitModel==INDEX_NONE) return {};
    const FTransform T=AttachmentOffset(FitModel,FitMod);
    const FVector P=T.GetTranslation(); const FRotator R=T.Rotator();
    return FString::Printf(TEXT("%s  /  %s\nPosition (cm)   %.2f   %.2f   %.2f     Rotation (roll/pitch/yaw)   %.2f   %.2f   %.2f\n[  ]  previous/next     Arrows  right/up     =/minus  forward/back\nCtrl  rotate     Shift  fine     Home  reset this fit     Enter  save all     F7  exit/discard\n%s"),
        Arsenal[FitModel].Label,WeaponMods[FitMod].Name,P.X,P.Y,P.Z,R.Roll,R.Pitch,R.Yaw,*FitStatus);
}
