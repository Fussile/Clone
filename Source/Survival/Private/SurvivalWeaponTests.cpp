#include "SurvivalArsenal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "Materials/Material.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "SurvivalWeaponMods.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalHeldFirearmActions, "Survival.Weapons.HeldFirearmActions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalHeldFirearmActions::RunTest(const FString& Parameters)
{
    for (const auto& Weapon : Arsenal)
    {
        const FString Model(Weapon.Asset);
        const bool bAutomatic = Model == TEXT("AK12") || Model == TEXT("HK416") ||
            Model == TEXT("MP7") || Model == TEXT("Scorpion");
        TestEqual(Model + TEXT(" default automatic fire"), Weapon.AutomaticInterval > 0.f, bAutomatic);
        if (!bAutomatic && Model != TEXT("Python357") && Model != TEXT("DesertEagle") && Model != TEXT("PumpShotgun")) continue;

        const TCHAR* Actions = bAutomatic ? TEXT("SightActions") : TEXT("SurvivorGrip");
        const FString Folder = FString::Printf(TEXT("/Game/Art/Crossroads/Arsenal/%s/%s/"), Weapon.Asset, Actions);
        const auto* Rig = LoadObject<USkeletalMesh>(nullptr, *(Folder + TEXT("Rig0.Rig0")));
        if (!TestNotNull(Model + TEXT(" held rig"), Rig)) continue;
        if (!bAutomatic)
        {
            for (const TCHAR* Marker : {TEXT("RearSight"), TEXT("FrontSight"), TEXT("SightUp")})
                TestTrue(Model + TEXT(" contains ") + Marker, Rig->GetRefSkeleton().FindBoneIndex(FName(Marker)) != INDEX_NONE);
        }
        if (Model == TEXT("Python357"))
        {
            float Previous = 0.f;
            for (int32 Count = 1; Count <= 6; ++Count)
            {
                const FString ClipName = Count == 6 ? FString(TEXT("Reload")) : FString::Printf(TEXT("Insert%d"), Count);
                const FString Path = Folder + ClipName + TEXT(".") + ClipName;
                const auto* Reload = LoadObject<UAnimSequence>(nullptr, *Path);
                if (!TestNotNull(Path, Reload)) continue;
                TestTrue(Path + TEXT(" loads the held skeleton"), Reload->GetSkeleton() == Rig->GetSkeleton());
                TestTrue(Path + TEXT(" adds one insertion"), Reload->GetPlayLength() > Previous);
                Previous = Reload->GetPlayLength();
            }
        }
        TSet<const UAnimSequence*> Distinct;
        for (const TCHAR* Role : {TEXT("Idle"), TEXT("Walk"), TEXT("Fire"), TEXT("Reload")})
        {
            const FString Path = Folder + Role + TEXT(".") + Role;
            const auto* Clip = LoadObject<UAnimSequence>(nullptr, *Path);
            if (!TestNotNull(Path, Clip)) continue;
            TestTrue(Path + TEXT(" animates the held skeleton"), Clip->GetSkeleton() == Rig->GetSkeleton());
            TestTrue(Path + TEXT(" contains a timed action"), Clip->GetPlayLength() > 0.f);
            Distinct.Add(Clip);
        }
        TestEqual(Model + TEXT(" independent actions"), Distinct.Num(), 4);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalOpticWindows, "Survival.Weapons.OpticWindows",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSurvivalOpticWindows::RunTest(const FString& Parameters)
{
    for (int32 Mod = 0; Mod < WeaponModCount; ++Mod)
        TestEqual(TEXT("Inventory item returns to its original mount definition"), AttachmentIndex(AttachmentItem(Mod)), Mod);
    TestTrue(TEXT("Both reflex options fit the two supported pistols"),
        FirearmAccepts(0, RailReflex) && FirearmAccepts(2, RailReflex)
        && FirearmAccepts(0, ReflexSight) && FirearmAccepts(2, ReflexSight));
    TestTrue(TEXT("Holographic sight fits the HK416; pistols use compact optics"),
        FirearmAccepts(6, HoloSight) && !FirearmAccepts(0, HoloSight) && !FirearmAccepts(2, HoloSight));
    TestTrue(TEXT("The HK416 can equip the IR sight and illuminator together"),
        FirearmAccepts(6, IRSight) && FirearmAccepts(6, IRIlluminator)
        && WeaponMods[IRSight].Slot != WeaponMods[IRIlluminator].Slot);
    for (int32 Model = 0; Model < UE_ARRAY_COUNT(Arsenal); ++Model)
    {
        TestEqual(FString::Printf(TEXT("Foregrip compatibility for model %d"), Model),
            FirearmAccepts(Model, Foregrip), Model == PumpShotgunModel || (Model >= 5 && Model <= 8));
        TestEqual(TEXT("Tube extension only fits the pump"), FirearmAccepts(Model, ExtendedTube), Model == PumpShotgunModel);
        TestEqual(TEXT("Action kit only fits the pump"), FirearmAccepts(Model, PumpActionKit), Model == PumpShotgunModel);
    }
    const auto* SensorMaterial = LoadObject<UMaterial>(nullptr,
        TEXT("/Game/Art/Crossroads/Arsenal/M_InfraredView.M_InfraredView"));
    if (TestNotNull(TEXT("Prepared infrared view material"), SensorMaterial))
        TestTrue(TEXT("Infrared is a camera effect"), SensorMaterial->MaterialDomain == MD_PostProcess);
    for (const TCHAR* Name : {TEXT("ReflexWindow"), TEXT("RailReflex"), TEXT("HoloWindow"),
                              TEXT("VariableEyepiece"), TEXT("InfraredWindow"), TEXT("ThermalSight")})
    {
        const FString Path = FString::Printf(TEXT("/Game/Art/Crossroads/Arsenal/%s/%s.%s"), Name, Name, Name);
        const auto* Optic = LoadObject<UStaticMesh>(nullptr, *Path);
        if (!TestNotNull(Path, Optic)) continue;
        const auto* Eye = Optic->FindSocket(TEXT("OpticEye"));
        const auto* Rim = Optic->FindSocket(TEXT("OpticRim"));
        if (!TestNotNull(Path + TEXT(" glass center"), Eye) || !TestNotNull(Path + TEXT(" clear radius"), Rim)) continue;
        const FVector Delta = Rim->RelativeLocation - Eye->RelativeLocation;
        TestTrue(Path + TEXT(" aperture lies inside housing"), Delta.Size() > .001 && Delta.Size() < Optic->GetBounds().BoxExtent.GetMax());
        TestTrue(Path + TEXT(" aperture lies on the optical plane"), FMath::Abs(FVector::DotProduct(Delta.GetSafeNormal(), Eye->RelativeRotation.Vector())) < .01);
    }
    return true;
}
#endif
