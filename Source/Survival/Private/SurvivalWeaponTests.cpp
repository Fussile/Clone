#include "SurvivalArsenal.h"
#include "SurvivalReloadPose.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "Materials/Material.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "SurvivalWeaponMods.h"
#include "SurvivalCharacter.h"
#include "SurvivalGear.h"
#include "SurvivalZombie.h"
#include "SurvivalSidearm.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEquippedHandlingTest, "Survival.Weapons.EquippedHandling",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEquippedHandlingTest::RunTest(const FString& Parameters)
{
    auto* World = UWorld::CreateWorld(EWorldType::Game,false);
    auto* Pawn = World->SpawnActor<ASurvivalCharacter>();
    if (!TestNotNull(TEXT("Equipped survivor"), Pawn)) { World->DestroyWorld(false); return false; }
    Pawn->DispatchBeginPlay();
    Pawn->EquipSidearm();
    Pawn->bHasRifle = true;
    for (int32 I=0; I<UE_ARRAY_COUNT(Arsenal); ++I)
    {
        const auto Family = Arsenal[I].Family;
        auto& Gun = Pawn->WeaponItems.AddDefaulted_GetRef();
        Gun.Item = Family;
        Gun.Firearm = I;
        Gun.Assembly.Initialize(Family,999);
        Pawn->Toolbelt[Pawn->ActiveHotbarSlot] = {Family,1,999,INDEX_NONE,I};
        Pawn->UpdateSidearmView();
        auto* Rig = Family == ESurvivalItem::Sidearm ? Pawn->SidearmViewmodel.Get() : Pawn->RifleViewmodel.Get();
        const FString Model = Arsenal[I].Label;
        TestNotNull(Model + TEXT(" animated rig"), Rig->GetSkeletalMeshAsset());
        TestTrue(Model + TEXT(" mount measures usable length"), FVector::Dist(Rig->GetSocketLocation(TEXT("MountRear")),
            Rig->GetSocketLocation(TEXT("MountMuzzle"))) > 1.);
        auto* WorldMesh = Family == ESurvivalItem::Sidearm ? Pawn->Sidearm->GetWeaponMesh() : Pawn->RifleWorldMesh.Get();
        TestNotNull(Model + TEXT(" world and portrait geometry"),WorldMesh->GetStaticMesh().Get());
        Pawn->ToggleView();
        TestEqual(Model+TEXT(" third-person action rig"),Pawn->ThirdPersonWeaponRig(),Rig);
        Rig->TickAnimation(0.f,false);
        Rig->RefreshBoneTransforms();
        Pawn->GetMesh()->TickAnimation(0.f,false);
        Pawn->GetMesh()->RefreshBoneTransforms();
        for (bool Left : {false,true})
        {
            if (Left && Family==ESurvivalItem::Knife) continue;
            const FName Grip = Left ? TEXT("GripPalmLeft") : TEXT("GripPalmRight");
            const FName Hand = Left ? TEXT("LeftHand") : TEXT("RightHand");
            const double Gap = FVector::Dist(Pawn->GetMesh()->GetSocketLocation(Hand),Rig->GetSocketLocation(Grip));
            TestTrue(FString::Printf(TEXT("%s %s wrist to grip %.1f cm"),*Model,*Hand.ToString(),Gap),
                Rig->DoesSocketExist(Grip) && Gap < 18.);
        }
        Pawn->ToggleView();
        TestTrue(Model+TEXT(" first-person framing restored"),Pawn->WeaponSwayRoot->GetRelativeLocation().IsNearlyZero());
        for (int32 Mod=0; Mod<WeaponModCount; ++Mod)
        {
            if (!FirearmAccepts(I,Mod)) continue;
            Gun.Mods = 1ull << Mod;
            Pawn->RefreshAttachments();
            for (const UStaticMeshComponent* Part : Pawn->AttachmentMeshes)
            {
                TestTrue(Model + TEXT(" attached geometry"), Part && Part->GetStaticMesh() && Part->GetAttachParent() &&
                    !Part->GetComponentTransform().ContainsNaN());
            }
        }
        if (IsFieldWeapon(Family))
        {
            if (Family!=ESurvivalItem::Knife)
            {
                TestNotNull(Model + TEXT(" missed nock"), Pawn->BowNock.Get());
                TestTrue(Model + TEXT(" independent draw hand"), Rig->GetBoneIndex(TEXT("NockHand"))!=INDEX_NONE);
            }
            if (Family>=ESurvivalItem::PrimitiveBow && Family<=ESurvivalItem::CompoundBow)
            {
                Pawn->Items.Arrows = 2;
                Pawn->FearPercent = 90;
                Pawn->UseFieldWeapon(Family);
                Pawn->UpdateFieldPresentation(Family,1.f/60.f);
                TestEqual(Model+TEXT(" plays missed nock on draw"),Pawn->CurrentRifleAnimation.Get(),Pawn->BowNock.Get());
                TestEqual(Model+TEXT(" draw waits for nock"),Pawn->FieldDrawFraction(),0.);
                Pawn->ReleaseAutomatic();
                TestEqual(Model+TEXT(" early release keeps both arrows"),int32(Pawn->Items.Arrows),2);
                Pawn->FearPercent = 0;
                Pawn->UseFieldWeapon(Family);
                Pawn->UpdateFieldPresentation(Family,1.f/60.f);
                TestEqual(Model+TEXT(" calm draw plays normal pose"),Pawn->CurrentRifleAnimation.Get(),Pawn->RifleHold.Get());
                Pawn->ReleaseAutomatic();
            }
            continue;
        }
        UAnimSequence* Normal = Family==ESurvivalItem::Sidearm ? Pawn->ViewmodelReload.Get() : Pawn->RifleReload.Get();
        if (!TestNotNull(Model + TEXT(" normal reload"),Normal)) continue;
        Pawn->FearPercent = 0;
        TestEqual(Model + TEXT(" calm reload"), Pawn->ChooseReloadPose(Normal), Normal);
        Pawn->FearPercent = 90;
        const auto* Miss = Pawn->ChooseReloadPose(Normal);
        TestTrue(Model + TEXT(" distinct fear reload on same skeleton"), Miss && Miss!=Normal && Miss->GetSkeleton()==Normal->GetSkeleton());

    }
    Pawn->WeaponItems.Last().Mods = 0;
    Pawn->ChangeItemCount(ESurvivalItem::Shells, 3);
    const int32 Reserve = Pawn->GetRifleReserve();
    Pawn->ReloadRifle();
    TestTrue(TEXT("Pump starts an actual reload"), Pawn->IsRifleReloading());
    const double Total = Pawn->RifleReloadDuration;
    for (int32 Shell=0; Shell<3; ++Shell)
    {
        Pawn->RifleReloadAt = World->GetTimeSeconds()+Total-(SurvivalReloadPose::Seated+.01+Shell*SurvivalReloadPose::Loop);
        Pawn->UpdateRifle();
        TestEqual(TEXT("Tube gains each seated shell"),Pawn->GetRifleAmmo(),Shell+1);
        TestEqual(TEXT("Reserve decreases once per insertion"),Pawn->GetRifleReserve(),Reserve-Shell-1);
    }
    Pawn->RifleReloadAt = World->GetTimeSeconds();
    Pawn->UpdateRifle();
    TestFalse(TEXT("Shotgun lowers after the final insertion"),Pawn->IsRifleReloading());
    for (const auto Kind : {EEncounterEnemy::Walker, EEncounterEnemy::Runner, EEncounterEnemy::Toxic})
    {
        auto* Enemy = World->SpawnActor<ASurvivalZombie>(FVector(750.*(1+int32(Kind)),0,100),FRotator::ZeroRotator);
        if (!TestNotNull(TEXT("Armor wearer"),Enemy)) continue;
        Enemy->EnemyKind = Kind;
        Enemy->ArmorMask = 3;
        Enemy->DispatchBeginPlay();
        TInlineComponentArray<USkeletalMeshComponent*> Parts(Enemy);
        int32 Worn = 0;
        for (auto* Part : Parts)
            if (Part->GetAttachParent()==Enemy->GetMesh() && Part->GetSkeletalMeshAsset() &&
                Enemy->GetMesh()->GetBoneIndex(Part->GetAttachSocketName())!=INDEX_NONE) ++Worn;
        TestEqual(FString::Printf(TEXT("Helmet and vest on variant %d"),int32(Kind)), Worn, 2);
    }
    for (int32 Index=0; Index<UE_ARRAY_COUNT(SurvivalGear); ++Index)
    {
        Pawn->WornGear = {FIntVector(Index,40,0)};
        Pawn->RefreshGear();
        TestTrue(FString(SurvivalGear[Index].Label)+TEXT(" follows the player skeleton"),Pawn->GearMeshes.Num()==1 &&
            Pawn->GearMeshes[0]->LeaderPoseComponent.Get()==Pawn->GetMesh());
    }
    Pawn->WornGear.Reset();
    TArray<int32> Tops, Trousers;
    for (int32 I=0; I<UE_ARRAY_COUNT(SurvivalGear); ++I)
    {
        const auto& Gear = SurvivalGear[I];
        if (!Gear.MeshOverride || !FStringView(Gear.MeshOverride).EndsWith(TEXT("_top"))) continue;
        const FString TrouserId = FString(Gear.Id)+TEXT("_trousers");
        for (int32 J=0; J<UE_ARRAY_COUNT(SurvivalGear); ++J)
        {
            if (TrouserId!=SurvivalGear[J].Id) continue;
            Tops.Add(I);
            Trousers.Add(J);
            Pawn->OwnedGear.Emplace(I,40,0);
            Pawn->OwnedGear.Emplace(J,40,0);
            break;
        }
    }
    TestEqual(TEXT("Four outfits have matching separates"),Tops.Num(),4);
    for (int32 I=0; I<Tops.Num(); ++I)
    {
        const int32 Top = Tops[I], Legs = Trousers[(I+1)%Trousers.Num()];
        Pawn->ServerSetGearEquipped_Implementation(Top,true,40,0);
        Pawn->ServerSetGearEquipped_Implementation(Legs,true,40,0);
        TestTrue(TEXT("Can mix different uniform sets"),Pawn->IsWearing(Top) && Pawn->IsWearing(Legs) && Pawn->GearMeshes.Num()==2);
        Pawn->ServerSetGearEquipped_Implementation(Top,false,40,0);
        TestTrue(TEXT("Removing top keeps trousers equipped"),!Pawn->IsWearing(Top) && Pawn->IsWearing(Legs) && Pawn->GearMeshes.Num()==1);
    }
    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShotgunReloadLoop, "Survival.Weapons.ContinuousShellReload",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShotgunReloadLoop::RunTest(const FString& Parameters)
{
    using namespace SurvivalReloadPose;
    for (int32 Count = 1; Count <= 8; ++Count)
    {
        for (int32 I = 0; I < Count; ++I)
        {
            const double Contact = Seated+I*Loop;
            TestEqual(TEXT("Unseated shell can be interrupted"), ShotgunSeated(Contact-.001, Count), I);
            TestEqual(TEXT("One shell consumed at contact"), ShotgunSeated(Contact+.001, Count), I+1);
            TestTrue(TEXT("Hand reaches same insertion pose"), FMath::IsNearlyEqual(ShotgunClipTime(Contact, Count), Seated, .0001));
        }
        TestTrue(TEXT("Single closing action"), FMath::IsNearlyEqual(ShotgunClipTime(2.1083+(Count-1)*Loop,Count),2.1083,.0001));
    }
    return true;
}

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

#if WITH_DEV_AUTOMATION_TESTS
#include "SurvivalCharacter.h"
#include "SurvivalGear.h"
#include "SurvivalWeaponMods.h"
#include "Engine/World.h"
#include "Components/SpotLightComponent.h"
#include "GameFramework/InputSettings.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNightEquipmentControlTest, "Survival.Equipment.NightVisionControls",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNightEquipmentControlTest::RunTest(const FString&)
{
    TArray<FInputActionKeyMapping> Keys;
    GetDefault<UInputSettings>()->GetActionMappingByName(TEXT("PersonalLight"),Keys);
    TestTrue(TEXT("F is mapped to equipment lights"),Keys.ContainsByPredicate(
        [](const auto& Key){ return Key.Key == EKeys::F; }));
    auto* World=UWorld::CreateWorld(EWorldType::Game,false);
    auto* Player=World->SpawnActor<ASurvivalCharacter>();
    if (!TestNotNull(TEXT("Player"),Player)) { World->DestroyWorld(false); return false; }
    int32 Quad=INDEX_NONE, Binos=INDEX_NONE;
    for (int32 I=0; I<UE_ARRAY_COUNT(SurvivalGear); ++I)
    {
        const FStringView Id(SurvivalGear[I].Id);
        if (Id==TEXT("quad_night_vision_goggle")) Quad=I;
        if (Id==TEXT("ir_binoculars")) Binos=I;
    }
    Player->ActiveHotbarSlot=0;
    Player->Toolbelt[0].WeaponId=INDEX_NONE;
    Player->WornGear={FIntVector(Quad,100,0)};
    Player->TogglePersonalLight();
    TestTrue(TEXT("Worn goggles switch on with empty hands"),Player->bNightVisionOn);
    TestTrue(TEXT("Panoramic goggles select the open view"),Player->WornNightDevice()==ASurvivalCharacter::ENightDevice::Goggles);
    const int32 Weapon=Player->WeaponItems.AddDefaulted();
    Player->Toolbelt[0].Item=ESurvivalItem::Rifle;
    Player->Toolbelt[0].WeaponId=Weapon;
    auto* Lamp=NewObject<USpotLightComponent>(Player);
    Player->WhiteLamp=Lamp;
    for (int32 Mod : {int32(Flashlight),int32(IRIlluminator)})
    {
        Player->WeaponItems[Weapon].Mods=1ull<<Mod;
        Player->TogglePersonalLight();
        TestTrue(TEXT("F turns on the mounted emitter"),Player->HeldLightOn());
        TestTrue(TEXT("Goggles stay enabled while the weapon has control"),Player->bNightVisionOn);
        Player->TogglePersonalLight();
        TestFalse(TEXT("Second press turns off the emitter"),Player->HeldLightOn());
        TestFalse(TEXT("Visible spotlight follows its switch"),Lamp->IsVisible());
    }
    Player->Toolbelt[0].WeaponId=INDEX_NONE;
    Player->TogglePersonalLight();
    TestFalse(TEXT("Holstering returns control to the goggles"),Player->bNightVisionOn);
    Player->WornGear={FIntVector(Binos,100,0)};
    Player->TogglePersonalLight();
    TestTrue(TEXT("Binoculars use the enabled night sensor and restricted aperture"),
        Player->bNightVisionOn && Player->WornNightDevice()==ASurvivalCharacter::ENightDevice::Binoculars);
    World->DestroyWorld(false);
    return true;
}
#endif
