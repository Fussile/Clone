#include "SurvivalBodyMesh.h"
#include "SurvivalCharacter.h"
#include "Engine/SkeletalMesh.h"

namespace
{
void FitHeldRigToReach(USurvivalBodyMesh& Body, USkeletalMeshComponent& Held, const TArray<FTransform>& Pose)
{
    auto* Mount = Held.GetAttachParent();
    const auto* Camera = Mount ? Mount->GetAttachParent() : nullptr;
    if (!Camera) return;
    const FVector PreviousOffset = Mount->GetComponentLocation() - Camera->GetComponentLocation();
    struct FReach { FVector ShoulderToPalm; double Radius; };
    TArray<FReach,TInlineAllocator<2>> Arms;
    for (bool Left : {false,true})
    {
        const FName Grip = Left ? TEXT("GripPalmLeft") : TEXT("GripPalmRight");
        const int32 Upper = Body.GetBoneIndex(Left ? TEXT("LeftArm") : TEXT("RightArm"));
        const int32 Lower = Body.GetBoneIndex(Left ? TEXT("LeftForeArm") : TEXT("RightForeArm"));
        const int32 Hand = Body.GetBoneIndex(Left ? TEXT("LeftHand") : TEXT("RightHand"));
        if (!Held.DoesSocketExist(Grip) || !Pose.IsValidIndex(Upper) || !Pose.IsValidIndex(Lower) ||
            !Pose.IsValidIndex(Hand)) continue;
        const FTransform& World = Body.GetComponentTransform();
        const FVector Shoulder = World.TransformPosition(Pose[Upper].GetLocation());
        const FVector Elbow = World.TransformPosition(Pose[Lower].GetLocation());
        const FVector Wrist = World.TransformPosition(Pose[Hand].GetLocation());
        const double Length = FVector::Dist(Shoulder,Elbow) + FVector::Dist(Elbow,Wrist);
        if (Length > 1.) Arms.Add({Held.GetSocketLocation(Grip)-PreviousOffset-Shoulder, Length*.95});
    }
    // Move the animated rig as a unit, leaving both elbows room to bend.
    FVector Offset = FVector::ZeroVector;
    for (int32 Pass=0; Pass<6; ++Pass)
    {
        bool Adjusted = false;
        for (const FReach& Arm : Arms)
        {
            const FVector Reach = Arm.ShoulderToPalm + Offset;
            const double Length = Reach.Size();
            if (Length <= Arm.Radius+.01) continue;
            Offset -= Reach*((Length-Arm.Radius)/Length);
            Adjusted = true;
        }
        if (!Adjusted) break;
    }
    if (!Offset.Equals(PreviousOffset,.01))
        Mount->SetRelativeLocation(Camera->GetComponentTransform().InverseTransformVector(Offset));
}
}

void USurvivalBodyMesh::FinalizeBoneTransform()
{
    const auto* Pawn = Cast<ASurvivalCharacter>(GetOwner());
    auto* Held = Pawn ? Pawn->ThirdPersonWeaponRig() : nullptr;
    if (Held && bNeedToFlipSpaceBaseBuffers && GetSkeletalMeshAsset())
    {
        const auto& Ref = GetSkeletalMeshAsset()->GetRefSkeleton();
        auto& Bones = GetEditableComponentSpaceTransforms();
        FitHeldRigToReach(*this,*Held,Bones);
        for (bool Left : {false,true})
        {
            const FName Grip = Left ? TEXT("GripPalmLeft") : TEXT("GripPalmRight");
            const int32 Arm = GetBoneIndex(Left ? TEXT("LeftArm") : TEXT("RightArm"));
            const int32 Forearm = GetBoneIndex(Left ? TEXT("LeftForeArm") : TEXT("RightForeArm"));
            const int32 Hand = GetBoneIndex(Left ? TEXT("LeftHand") : TEXT("RightHand"));
            const int32 Finger = GetBoneIndex(Left ? TEXT("LeftHandMiddle1") : TEXT("RightHandMiddle1"));
            if (!Held->DoesSocketExist(Grip) || !Bones.IsValidIndex(Arm) || !Bones.IsValidIndex(Forearm) ||
                !Bones.IsValidIndex(Hand) || !Bones.IsValidIndex(Finger)) continue;
            const FVector Shoulder = Bones[Arm].GetLocation();
            const FVector Elbow = Bones[Forearm].GetLocation();
            const FVector Wrist = Bones[Hand].GetLocation();
            const FVector Palm = GetComponentTransform().InverseTransformPosition(Held->GetSocketLocation(Grip));
            const double Upper = FVector::Dist(Shoulder, Elbow), Lower = FVector::Dist(Elbow,Wrist);
            if (Upper < .1 || Lower < .1) continue;
            const FVector Target = Palm - (Palm-Shoulder).GetSafeNormal()*FVector::Dist(Bones[Finger].GetLocation(),Wrist)*.65;
            const FVector Reach = (Target-Shoulder).GetSafeNormal();
            if (Reach.IsNearlyZero()) continue;
            const double D = FMath::Clamp(FVector::Dist(Target,Shoulder),FMath::Abs(Upper-Lower)+.01,Upper+Lower-.01);
            const FVector RestPole = GetComponentTransform().InverseTransformVectorNoScale(
                Pawn->GetActorRightVector()*(Left ? -.55 : .55)-Pawn->GetActorUpVector());
            FVector Pole = FVector::VectorPlaneProject(RestPole,Reach).GetSafeNormal();
            if (Pole.IsNearlyZero())
            {
                FVector Perpendicular;
                Reach.FindBestAxisVectors(Pole, Perpendicular);
            }
            const double Along = (Upper*Upper-Lower*Lower+D*D)/(2.*D);
            const FVector NewElbow = Shoulder + Along*Reach + Pole*FMath::Sqrt(FMath::Max(0.,Upper*Upper-Along*Along));
            const FVector NewWrist = Shoulder + D*Reach;
            const FQuat UpperTurn = FQuat::FindBetweenNormals((Elbow-Shoulder).GetSafeNormal(),(NewElbow-Shoulder).GetSafeNormal());
            const FQuat LowerTurn = FQuat::FindBetweenNormals((Wrist-Elbow).GetSafeNormal(),(NewWrist-NewElbow).GetSafeNormal());
            const FQuat HandTurn = FQuat::FindBetweenNormals((Bones[Finger].GetLocation()-Wrist).GetSafeNormal(),
                (Palm-NewWrist).GetSafeNormal());
            for (int32 I=Arm; I<Bones.Num(); ++I)
            {
                const bool InHand = I==Hand || Ref.BoneIsChildOf(I,Hand);
                const bool InForearm = I==Forearm || Ref.BoneIsChildOf(I,Forearm);
                if (I!=Arm && !InHand && !InForearm && !Ref.BoneIsChildOf(I,Arm)) continue;
                const auto& Turn = InHand ? HandTurn : InForearm ? LowerTurn : UpperTurn;
                const FVector Before = InHand ? Wrist : InForearm ? Elbow : Shoulder;
                const FVector After = InHand ? NewWrist : InForearm ? NewElbow : Shoulder;
                Bones[I].SetLocation(After+Turn.RotateVector(Bones[I].GetLocation()-Before));
                Bones[I].SetRotation((Turn*Bones[I].GetRotation()).GetNormalized());
            }
        }
    }
    Super::FinalizeBoneTransform();
}
