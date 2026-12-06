#include "SurvivalCharacter.h"
#include "SurvivalAcoustics.h"
#include "Camera/CameraComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/World.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
using Item=ESurvivalItem;
struct FUsePresentation
{
    const TCHAR* Package;
    const TCHAR* InHand;
    const TCHAR* Status;
    float Duration;
};
constexpr FUsePresentation Uses[]={
    {TEXT("Epinephrine"),TEXT("Epinephrine"),TEXT("Adrenaline surge · blood pressure support, stamina, shaky aim"),1.6f},
    {TEXT("Amphetamines"),TEXT("Tablet"),TEXT("Stimulated · stamina and weapon proficiency, increased thirst"),2.0f},
    {TEXT("Vicodin"),TEXT("Tablet"),TEXT("Pain relief · health and concussion recovery"),2.0f},
    {TEXT("EnergyDrink"),TEXT("EnergyDrink"),TEXT("Caffeinated · stamina support"),2.4f},
    {TEXT("Cigarettes"),TEXT("Cigarette"),TEXT("Nicotine · reduced fear, hunger threshold 20%, lower sprint endurance"),3.5f},
    {TEXT("Beer"),TEXT("Beer"),TEXT("Intoxicated · reduced fear, blunt injury risk and shock, unsteady aim"),2.8f}
};
static_assert(UE_ARRAY_COUNT(Uses)==int(SurvivalPharma::Effect::Count));
int32 UseIndex(Item I) {return int32(I)-int32(Item::Epinephrine);}
UStaticMesh* ConsumableMesh(const TCHAR* Name)
{
    const FString Path=FString::Printf(TEXT("/Game/Art/Crossroads/Consumables/%s/%s.%s"),Name,Name,Name);
    return LoadObject<UStaticMesh>(nullptr,*Path);
}
}
void ASurvivalCharacter::BeginConsumption(ESurvivalItem ItemUsed)
{
    Consuming=ItemUsed;
    UseElapsed=0;
    const auto& Use=Uses[UseIndex(ItemUsed)];
    ConsumptionProp->SetStaticMesh(ConsumableMesh(Use.Package));
    ConsumptionHand->SetStaticMesh(ConsumableMesh(TEXT("ConsumptionHand")));
    if (bInventoryOpen) SetInventoryOpen(false);
    const TCHAR* Clip=ItemUsed==Item::Epinephrine ? TEXT("Inject") : ItemUsed==Item::Cigarettes ? TEXT("Smoke") :
        (ItemUsed==Item::Beer || ItemUsed==Item::EnergyDrink) ? TEXT("Sip") : TEXT("Swallow");
    const FString Path=FString::Printf(TEXT("/Game/Art/Crossroads/Consumables/UseActions/%s.%s"),Clip,Clip);
    ConsumptionClip=LoadObject<UAnimSequence>(nullptr,*Path);
    if (ConsumptionClip)
    {
        GetMesh()->PlayAnimation(ConsumptionClip,false);
        GetMesh()->SetPlayRate(ConsumptionClip->GetPlayLength()/Use.Duration);
        CurrentAnimation=nullptr;
    }
    ReleaseTrigger();
    bAimHeld=false;
    UpdateSidearmView();
    Acoustics->Action(ESurvivalSound::Cloth);
    UpdateConsumption(0);
}

void ASurvivalCharacter::UpdateConsumption(float Dt)
{
    if (!IsPharmaceuticalOrRecreational(Consuming)) return;
    const int32 Index=UseIndex(Consuming);
    const auto& Use=Uses[Index];
    const float Previous=UseElapsed/Use.Duration;
    UseElapsed+=Dt;
    const float Phase=UseElapsed/Use.Duration;
    if (HealthPoints>0 && Previous<.60f && Phase>=.60f)
    {
        Pharmacology.start(static_cast<SurvivalPharma::Effect>(Index));
        if (Consuming==Item::EnergyDrink || Consuming==Item::Beer) Vitals.Thirst=FMath::Min(100.f,Vitals.Thirst+6.f);
        if (Consuming==Item::Epinephrine) Vitals.Stamina=FMath::Min(100.f,Vitals.Stamina+15.f);
    }
    if (HealthPoints<=0 || Phase>=1.f)
    {
        Consuming=Item::None;
        ConsumptionClip=nullptr;
        GetMesh()->SetPlayRate(1.f);
        ConsumptionProp->SetVisibility(false,true);
        UpdateSidearmView();
        return;
    }
    if (Previous<.23f && Phase>=.23f && FCString::Strcmp(Use.Package,Use.InHand)!=0)
        ConsumptionProp->SetStaticMesh(ConsumableMesh(Use.InHand));
    const bool Smoke=Consuming==Item::Cigarettes;
    const bool Drink=Consuming==Item::Beer || Consuming==Item::EnergyDrink;
    const bool Inject=Consuming==Item::Epinephrine;
    const float Raise=FMath::SmoothStep(.18f,.54f,Phase)*(1.f-FMath::SmoothStep(.73f,1.f,Phase));
    const float Sip=Raise*(Drink ? 68.f : Smoke ? 84.f : Inject ? -90.f : 22.f);
    const bool Visible=!bInventoryOpen && IsLocallyControlled();
    ConsumptionProp->SetVisibility(Visible);
    ConsumptionHand->SetVisibility(Visible && !bThirdPerson);
    if (bThirdPerson)
    {
        const FVector Palm=GetMesh()->GetSocketLocation(TEXT("RightHand"));
        const FVector Target=Inject ? GetMesh()->GetSocketLocation(TEXT("LeftForeArm")) :
            GetMesh()->GetSocketLocation(TEXT("Head"))+GetActorForwardVector()*10.;
        ConsumptionProp->SetWorldLocationAndRotation(ConsumptionClip ? Palm : FMath::Lerp(Palm,Target,double(Raise)),
            GetActorRotation()+FRotator(Sip,0,0));
    }
    else
    {
        const FVector Ready(38,17,-23);
        const FVector Target=Inject ? FVector(31,-7,-22) : FVector(15,4,-9);
        ConsumptionProp->SetRelativeLocationAndRotation(FMath::Lerp(Ready,Target,double(Raise)),
            FRotator(Sip,-8,3));
        ConsumptionHand->SetRelativeLocation(Drink ? FVector(0,1,-2) : FVector(0,1,-3));
    }
}

void ASurvivalCharacter::AppendPharmaceuticalStatus(TArray<FString>& Lines) const
{
    for (int32 I=0; I<UE_ARRAY_COUNT(Uses); ++I)
        if (Pharmacology.remaining[I]>0)
            Lines.Add(FString::Printf(TEXT("%s (%ds)"),Uses[I].Status,FMath::CeilToInt(Pharmacology.remaining[I])));
}

void ASurvivalCharacter::UpdateWoundPins()
{
    using namespace SurvivalInjury;
    static const FName Bones[]={TEXT("Head"),TEXT("Spine2"),TEXT("Spine"),TEXT("LeftForeArm"),TEXT("RightForeArm"),TEXT("LeftLeg"),TEXT("RightLeg")};
    static_assert(UE_ARRAY_COUNT(Bones)==SiteCount);
    WoundPins.SetNum(SiteCount);
    for (int32 I=0; I<SiteCount; ++I)
    {
        const auto& SiteWounds=Injuries.wounds[I];
        bool Active=false,Supported=true;
        for (int32 C=0; C<Count; ++C)
        {
            if (SiteWounds[C]<=0) continue;
            Active=true;
            const bool Leg=C==int(Condition::Sprain)||C==int(Condition::Fracture);
            Supported &= (Leg && Injuries.support>0) || (C==int(Condition::ArmFracture) && Injuries.armSupport>0);
        }
        auto* Pin=WoundPins[I].Get();
        if (!Active) { if (Pin) Pin->SetVisibility(false); continue; }
        if (!Pin)
        {
            Pin=NewObject<UTextRenderComponent>(this);
            Pin->SetupAttachment(GetRootComponent());
            Pin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Pin->SetVisibleInSceneCaptureOnly(true);
            Pin->SetCastShadow(false);
            Pin->SetHorizontalAlignment(EHTA_Center);
            Pin->SetVerticalAlignment(EVRTA_TextCenter);
            Pin->SetWorldSize(9.f);
            Pin->SetText(FText::AsNumber(I+1));
            Pin->RegisterComponent();
            WoundPins[I]=Pin;
            PortraitCapture->ShowOnlyComponent(Pin);
        }
        const FVector Bone=GetMesh()->GetSocketLocation(Bones[I]);
        const FVector ToCamera=(PortraitCapture->GetComponentLocation()-Bone).GetSafeNormal();
        Pin->SetWorldLocationAndRotation(Bone+ToCamera*22.,ToCamera.Rotation());
        Pin->SetTextRenderColor(Supported ? FColor(92,224,185) : FColor(255,114,76));
        Pin->SetVisibility(true);
    }
}
