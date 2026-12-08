#include "CrossroadsWorldBake.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"

#include "Engine/SkeletalMesh.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace
{
struct FGunTriangle
{
    FVector Corners[3];
    int32 Section;
};

int32 PartNumber(FName ImportedName, const UMaterialInterface* Material, bool bScrapRifle)
{
    FString Label = ImportedName.ToString();
    if (!Label.Contains(TEXT("GunPart")) && Material) Label = Material->GetName();
    // The scrap rifle has a raised sling in its Other material. Its arc crosses the optic station.
    if (bScrapRifle && Label.Contains(TEXT("_Other"))) return INDEX_NONE;
    if (Label.Contains(TEXT("LoadingShell"))) return INDEX_NONE;
    const int32 Prefix = Label.Find(TEXT("GunPart"));
    return Prefix != INDEX_NONE && Label.Len() > Prefix + 7 ? Label[Prefix + 7] - '0' : INDEX_NONE;
}

// Intersect actual triangles with a plane across the weapon. Long, sparsely
// tessellated barrels have few vertices near their tips, but still intersect it.
FBox Slice(const TArray<FGunTriangle>& Triangles, double X, bool bIncludeMagazine)
{
    FBox Bounds(ForceInit);
    for (const auto& Triangle : Triangles)
    {
        if (Triangle.Section == 3 && !bIncludeMagazine) continue;
        for (int32 Edge = 0; Edge < 3; ++Edge)
        {
            const FVector A = Triangle.Corners[Edge], B = Triangle.Corners[(Edge + 1) % 3];
            if (A.X == X) Bounds += A;
            if ((A.X < X && B.X > X) || (B.X < X && A.X > X))
                Bounds += FMath::Lerp(A, B, (X - A.X) / (B.X - A.X));
        }
    }
    return Bounds;
}

FVector MajorAxis(const FVector& Size)
{
    if (Size.X >= Size.Y && Size.X >= Size.Z) return FVector::ForwardVector;
    return Size.Y >= Size.Z ? FVector::RightVector : FVector::UpVector;
}
}

bool UCrossroadsWorldBake::PrepareWeaponMounts(UObject* WeaponMesh, bool bPistol)
{
    auto* Static = Cast<UStaticMesh>(WeaponMesh);
    auto* Skinned = Cast<USkeletalMesh>(WeaponMesh);
    const FMeshDescription* Description = Static ? Static->GetMeshDescription(0) :
        Skinned ? Skinned->GetMeshDescription(0) : nullptr;
    if (!Description) return false;
    const FStaticMeshConstAttributes Attributes(*Description);
    const auto SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
    const auto Positions = Attributes.GetVertexPositions();
    TArray<FGunTriangle> Triangles;
    FBox Sections[] = {FBox(ForceInit), FBox(ForceInit), FBox(ForceInit), FBox(ForceInit)};
    FBox Entire(ForceInit);
    const bool bPump = WeaponMesh->GetPathName().Contains(TEXT("/PumpShotgun/"));
    const bool bScrapRifle = WeaponMesh->GetPathName().Contains(TEXT("/ScrapRifle/"));
    for (const FPolygonGroupID Group : Description->PolygonGroups().GetElementIDs())
    {
        const FName Name = SlotNames[Group];
        const UMaterialInterface* Material = nullptr;
        if (Static)
        {
            const auto* Slot = Static->GetStaticMaterials().FindByPredicate([Name](const FStaticMaterial& M) {
                return M.MaterialSlotName == Name || M.ImportedMaterialSlotName == Name;
            });
            if (Slot) Material = Slot->MaterialInterface;
        }
        else
        {
            const auto* Slot = Skinned->GetMaterials().FindByPredicate([Name](const FSkeletalMaterial& M) {
                return M.MaterialSlotName == Name || M.ImportedMaterialSlotName == Name;
            });
            if (Slot) Material = Slot->MaterialInterface;
        }
        const int32 Section = PartNumber(Name, Material, bScrapRifle);
        if (Section < 0 || Section >= 4) continue; // Excludes arms and removable factory optic.
        for (const FTriangleID Id : Description->GetPolygonGroupTriangles(Group))
        {
            auto& T = Triangles.AddDefaulted_GetRef();
            T.Section = Section;
            const auto Verts = Description->GetTriangleVertices(Id);
            for (int32 I = 0; I < 3; ++I)
            {
                T.Corners[I] = FVector(Positions[Verts[I]]);
                Sections[Section] += T.Corners[I];
                Entire += T.Corners[I];
            }
        }
    }
    if (!Entire.IsValid) return false;
    FVector Forward, Up;
    FName Bone;
    FTransform Parent = FTransform::Identity;
    if (Skinned)
    {
        const auto& Ref = Skinned->GetRefSkeleton();
        const bool bSniper = Ref.FindBoneIndex(TEXT("ViewBreech")) != INDEX_NONE;
        const bool bSidearm = Ref.FindBoneIndex(TEXT("RearSight")) != INDEX_NONE;
        const int32 Rear = Ref.FindBoneIndex(bSniper ? TEXT("ViewBreech") : bSidearm ? TEXT("RearSight") : TEXT("GunRear"));
        const int32 Front = Ref.FindBoneIndex(bSniper ? TEXT("ViewMuzzle") : bSidearm ? TEXT("FrontSight") : TEXT("GunFront"));
        const int32 Top = Ref.FindBoneIndex(bSniper ? TEXT("ViewScopeEye") : bSidearm ? TEXT("SightUp") : TEXT("GunTop"));
        if (Rear == INDEX_NONE || Front == INDEX_NONE || Top == INDEX_NONE) return false;
        const FVector Start = Skinned->GetComposedRefPoseMatrix(Rear).GetOrigin();
        Forward = Skinned->GetComposedRefPoseMatrix(Front).GetOrigin() - Start;
        Up = Skinned->GetComposedRefPoseMatrix(Top).GetOrigin() - Start;
        const int32 Receiver = bSniper ? Ref.FindBoneIndex(TEXT("Sniper_base")) : Ref.GetParentIndex(Rear);
        if (Receiver == INDEX_NONE) return false;
        Bone = Ref.GetBoneName(Receiver);
        Parent = FTransform(Skinned->GetComposedRefPoseMatrix(Receiver));
    }
    else
    {
        Forward = MajorAxis(Entire.GetSize());
        const FVector Back = Sections[0].IsValid ? Sections[0].GetCenter() : Entire.GetCenter();
        const FVector Nose = Sections[2].IsValid ? Sections[2].GetCenter() : Entire.GetCenter();
        if (FVector::DotProduct(Forward, Nose - Back) < 0) Forward *= -1;
        Up = MajorAxis(Entire.GetSize() * (FVector::OneVector - Forward.GetAbs()));
        const FVector Lower = !bPistol && Sections[3].IsValid ? Sections[3].GetCenter() : Back;
        const FVector Upper = bPistol || bPump || !Sections[1].IsValid ? Nose : Sections[1].GetCenter();
        if (FVector::DotProduct(Up, Upper - Lower) < 0) Up *= -1;
    }
    if (FVector::CrossProduct(Forward.GetSafeNormal(), Up.GetSafeNormal()).IsNearlyZero()) return false;
    const FQuat Frame = FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat();
    FBox Body(ForceInit);
    for (auto& T : Triangles)
        for (auto& P : T.Corners)
        {
            P = Frame.UnrotateVector(P);
            if (T.Section != 3) Body += P;
        }
    if (!Body.IsValid || Body.GetSize().X <= UE_SMALL_NUMBER) return false;

    enum class EFace { Middle, Top, Bottom, Left, Right };
    struct FMount { const TCHAR* Name; double Fraction; EFace Face; };
    const FMount Mounts[] = {
        {TEXT("MountRear"), .006, EFace::Middle}, {TEXT("MountMuzzle"), .994, EFace::Middle},
        {TEXT("MountOptic"), bPistol ? .24 : .46, EFace::Top}, {TEXT("MountLaser"), .73, EFace::Right},
        {TEXT("MountLight"), .77, EFace::Left}, {TEXT("MountUnderbarrel"), .69, EFace::Bottom},
        {TEXT("MountMagazine"), bPump ? .96 : bPistol ? .22 : .52, EFace::Bottom}, {TEXT("MountSling"), .27, EFace::Left},
        {TEXT("MountAction"), .45, EFace::Right}, {TEXT("MountStock"), .12, EFace::Middle},
    };
    TArray<FTransform> Fits;
    for (const auto& Mount : Mounts)
    {
        const double X = FMath::Lerp(Body.Min.X, Body.Max.X, Mount.Fraction);
        FBox Section = Slice(Triangles, X, FCString::Strcmp(Mount.Name, TEXT("MountMagazine")) == 0);
        if (!Section.IsValid) return false;
        FVector Point = Section.GetCenter();
        if (bPump && FCString::Strcmp(Mount.Name, TEXT("MountMagazine")) == 0)
        {
            // Use the terminal cross section of the lower tube.
            TArray<FGunTriangle> Tube;
            for (const auto& T : Triangles) if (T.Section == 3) Tube.Add(T);
            const FBox TubeEnd = Slice(Tube, X, true);
            if (TubeEnd.IsValid)
            {
                Fits.Add(FTransform(Frame, Frame.RotateVector(TubeEnd.GetCenter())).GetRelativeTransform(Parent));
                continue;
            }
        }
        if (Mount.Face == EFace::Top) Point.Z = Section.Max.Z;
        if (Mount.Face == EFace::Bottom) Point.Z = Section.Min.Z;
        if (Mount.Face == EFace::Left) Point.Y = Section.Min.Y;
        if (Mount.Face == EFace::Right) Point.Y = Section.Max.Y;
        Fits.Add(FTransform(Frame, Frame.RotateVector(Point)).GetRelativeTransform(Parent));
    }
    WeaponMesh->Modify();
    for (int32 I = 0; I < UE_ARRAY_COUNT(Mounts); ++I)
    {
        const FName Name(Mounts[I].Name);
        const auto& Fit = Fits[I];
        if (Static)
        {
            auto* Socket = Static->FindSocket(Name);
            if (!Socket)
            {
                Socket = NewObject<UStaticMeshSocket>(Static);
                Socket->SocketName = Name;
                Static->AddSocket(Socket);
            }
            Socket->RelativeLocation = Fit.GetLocation();
            Socket->RelativeRotation = Fit.Rotator();
        }
        else
        {
            auto& Sockets = Skinned->GetMeshOnlySocketList();
            const auto* Existing = Sockets.FindByPredicate([Name](const auto& S) { return S && S->SocketName == Name; });
            auto* Socket = Existing ? Existing->Get() : NewObject<USkeletalMeshSocket>(Skinned);
            if (!Existing) Sockets.Add(Socket);
            Socket->SocketName = Name;
            FTransform LocalFit = Fit;
            Socket->BoneName = Bone;
            if (bPump && Name == FName(TEXT("MountUnderbarrel")))
            {
                const int32 Pump = Skinned->GetRefSkeleton().FindBoneIndex(TEXT("Pump_061"));
                if (Pump != INDEX_NONE)
                {
                    Socket->BoneName = Skinned->GetRefSkeleton().GetBoneName(Pump);
                    LocalFit = (Fit * Parent).GetRelativeTransform(FTransform(Skinned->GetComposedRefPoseMatrix(Pump)));
                }
            }
            Socket->RelativeLocation = LocalFit.GetLocation();
            Socket->RelativeRotation = LocalFit.Rotator();
            Socket->RelativeScale = LocalFit.GetScale3D();
        }
    }
    WeaponMesh->PostEditChange();
    WeaponMesh->MarkPackageDirty();
    return true;
}

bool UCrossroadsWorldBake::PrepareFieldMounts(UStaticMesh* WorldModel, USkeletalMesh* AnimatedModel)
{
    if (!WorldModel || !AnimatedModel) return false;
    const auto& Ref = AnimatedModel->GetRefSkeleton();
    const FName Markers[] = {TEXT("FieldRear"), TEXT("FieldFront"), TEXT("FieldTop"), TEXT("FieldOptic")};
    FVector Points[4];
    for (int32 Index = 0; Index < 4; ++Index)
    {
        int32 Joint = Ref.FindBoneIndex(Markers[Index]);
        if (Joint == INDEX_NONE) return false;
        FTransform Pose = Ref.GetRefBonePose()[Joint];
        while ((Joint = Ref.GetParentIndex(Joint)) != INDEX_NONE) Pose *= Ref.GetRefBonePose()[Joint];
        Points[Index] = Pose.GetLocation();
    }
    const FRotator Facing = FRotationMatrix::MakeFromXZ(Points[1] - Points[0], Points[2] - Points[0]).Rotator();
    const FName Mounts[] = {TEXT("MountRear"), TEXT("MountMuzzle"), TEXT("MountOptic")};
    const int32 Indices[] = {0, 1, 3};
    for (int32 Index = 0; Index < 3; ++Index)
    {
        auto* StaticSocket = WorldModel->FindSocket(Mounts[Index]);
        if (!StaticSocket)
        {
            StaticSocket = NewObject<UStaticMeshSocket>(WorldModel);
            StaticSocket->SocketName = Mounts[Index];
            WorldModel->AddSocket(StaticSocket);
        }
        StaticSocket->RelativeLocation = Points[Indices[Index]];
        StaticSocket->RelativeRotation = Facing;
        auto& Sockets = AnimatedModel->GetMeshOnlySocketList();
        const auto* Existing = Sockets.FindByPredicate([&](const auto& Entry){ return Entry && Entry->SocketName == Mounts[Index]; });
        auto* Socket = Existing ? Existing->Get() : NewObject<USkeletalMeshSocket>(AnimatedModel);
        if (!Existing) Sockets.Add(Socket);
        Socket->SocketName = Mounts[Index];
        Socket->BoneName = Markers[Indices[Index]];
        // Marker axes inherit the glTF import basis. Express the common frame in bone space.
        const int32 Joint = Ref.FindBoneIndex(Socket->BoneName);
        FTransform Rest = Ref.GetRefBonePose()[Joint];
        for (int32 Parent = Ref.GetParentIndex(Joint); Parent != INDEX_NONE; Parent = Ref.GetParentIndex(Parent))
            Rest *= Ref.GetRefBonePose()[Parent];
        Socket->RelativeRotation = (Rest.GetRotation().Inverse() * Facing.Quaternion()).Rotator();
    }
    WorldModel->PostEditChange();
    WorldModel->MarkPackageDirty();
    AnimatedModel->PostEditChange();
    AnimatedModel->MarkPackageDirty();
    return true;
}

bool UCrossroadsWorldBake::PrepareOpticWindow(UStaticMesh* Optic)
{
    const FMeshDescription* Mesh = Optic ? Optic->GetMeshDescription(0) : nullptr;
    if (!Mesh) return false;
    const FStaticMeshConstAttributes Attributes(*Mesh);
    const auto Positions = Attributes.GetVertexPositions();
    const auto SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
    FVector Center = FVector::ZeroVector;
    FVector Forward = FVector::ForwardVector;
    FVector Up = FVector::UpVector;
    double Radius = 0.;
    TArray<FVector> Glass;
    for (const FPolygonGroupID Group : Mesh->PolygonGroups().GetElementIDs())
    {
        const FName Name = SlotNames[Group];
        const int32 Slot = Optic->GetMaterialIndex(Name);
        const auto* Material = Slot >= 0 ? Optic->GetMaterial(Slot) : nullptr;
        const FString Label = Name.ToString() + TEXT(" ") + GetNameSafe(Material);
        if (!Label.Contains(TEXT("OpticFrame")) && !Label.Contains(TEXT("DRS_GLASS"))) continue;
        for (const FTriangleID Id : Mesh->GetPolygonGroupTriangles(Group))
        {
            const auto Vertices = Mesh->GetTriangleVertices(Id);
            if (Label.Contains(TEXT("DRS_GLASS")))
            {
                for (auto Vertex : Vertices) Glass.Add(FVector(Positions[Vertex]));
                continue;
            }
            for (int32 I = 0; I < 3; ++I)
            {
                Center = FVector(Positions[Vertices[I]]);
                FVector A = FVector(Positions[Vertices[(I+1)%3]]) - Center;
                FVector B = FVector(Positions[Vertices[(I+2)%3]]) - Center;
                if (FMath::Abs(FVector::DotProduct(A.GetSafeNormal(), B.GetSafeNormal())) > .02) continue;
                if (A.SizeSquared() > B.SizeSquared()) Swap(A, B);
                Forward = A.GetSafeNormal();
                Up = B.GetSafeNormal();
                Radius = B.Size();
                break;
            }
            if (Radius > 0.) break;
        }
        if (Radius > 0.) break;
    }
    if (!Glass.IsEmpty())
    {
        const FBox Body = Optic->GetBoundingBox();
        const FBox Panes(Glass);
        Forward = MajorAxis(Body.GetSize());
        if (FVector::DotProduct(Forward, Body.GetCenter() - Panes.GetCenter()) < 0.) Forward *= -1.;
        Up = FVector::UpVector;
        FBox Rear(ForceInit);
        for (const FVector& P : Glass)
            if (FVector::DotProduct(P - Panes.GetCenter(), Forward) < 0.) Rear += P;
        if (!Rear.IsValid) return false;
        Center = Rear.GetCenter();
        Radius = Rear.GetExtent().Z * .91;
    }
    if (Radius <= UE_SMALL_NUMBER) return false;
    const FRotator Rotation = FRotationMatrix::MakeFromXZ(Forward, Up).Rotator();
    for (const FName Name : {FName(TEXT("OpticEye")), FName(TEXT("OpticRim"))})
    {
        auto* Socket = Optic->FindSocket(Name);
        if (!Socket)
        {
            Socket = NewObject<UStaticMeshSocket>(Optic);
            Socket->SocketName = Name;
            Optic->AddSocket(Socket);
        }
        Socket->RelativeLocation = Name == TEXT("OpticEye") ? Center : Center + Up * Radius;
        Socket->RelativeRotation = Rotation;
    }
    Optic->PostEditChange();
    Optic->MarkPackageDirty();
    return true;
}

bool UCrossroadsWorldBake::BakeHandlingMiss(USkeletalMesh* Rig, UAnimSequence* Source, UAnimSequence* Variant,
    const TArray<FName>& MovingBones, float ContactFraction, float WeaponLength)
{
    if (!Rig || !Source || !Variant || Source == Variant || WeaponLength <= 0 ||
        Rig->GetSkeleton() != Source->GetSkeleton() || Source->GetSkeleton() != Variant->GetSkeleton()) return false;
    const auto* Data = Source->GetDataModel();
    const auto& Ref = Rig->GetRefSkeleton();
    const auto* Rail = Rig->FindSocket(TEXT("MountRear"));
    const auto* Muzzle = Rig->FindSocket(TEXT("MountMuzzle"));
    if (!Data || !Rail || !Muzzle) return false;
    const auto SocketPose = [&](const USkeletalMeshSocket* Socket) {
        return Socket->GetSocketLocalTransform() * FTransform(Rig->GetComposedRefPoseMatrix(Ref.FindBoneIndex(Socket->BoneName)));
    };
    const FTransform Frame = SocketPose(Rail);
    const double Units = FVector::Dist(Frame.GetLocation(), SocketPose(Muzzle).GetLocation()) / WeaponLength;
    const int32 Count = Ref.GetNum();
    TArray<FName> Names;
    Data->GetBoneTrackNames(Names);
    TArray<bool> Tracked, Moving;
    Tracked.Init(false, Count);
    Moving.Init(false, Count);
    for (int32 I = 0; I < Count; ++I)
    {
        Tracked[I] = Names.Contains(Ref.GetBoneName(I));
        const int32 Parent = Ref.GetParentIndex(I);
        Moving[I] = MovingBones.Contains(Ref.GetBoneName(I)) || (Parent >= 0 && Moving[Parent]);
    }
    if (!Moving.Contains(true) || Units <= 0.) return false;
    struct FKeys { TArray<FVector3f> P, S; TArray<FQuat4f> R; };
    TArray<FKeys> Keys;
    Keys.SetNum(Count);
    TArray<FTransform> World, Locals;
    World.SetNum(Count);
    Locals.SetNum(Count);
    const double Duration = Source->GetPlayLength();
    const double Contact = Duration * ContactFraction;
    const double Window = FMath::Min3(.46, Contact, Duration - Contact);
    if (Window <= 0.) return false;
    for (int32 K = 0; K < Data->GetNumberOfKeys(); ++K)
    {
        const double Time = Data->GetFrameRate().AsSeconds(K);
        const double T = FMath::Clamp((Time - Contact + Window) / Window, 0., 1.);
        // Approach outside the socket, withdraw briefly, then seat on the original frame.
        const double Miss = FMath::Square(FMath::Sin(PI*T));
        const double Back = FMath::Square(FMath::Sin(PI*FMath::Clamp((T-.36)/.64, 0., 1.)));
        const FFrameTime Sample = Data->GetFrameRate().AsFrameTime(FMath::Max(0., Time-.14*Back));
        for (int32 I=0; I<Count; ++I)
        {
            const FTransform Local = Tracked[I] ? Data->EvaluateBoneTrackTransform(Ref.GetBoneName(I), Sample, EAnimInterpolationType::Linear) : Ref.GetRefBonePose()[I];
            const int32 Parent = Ref.GetParentIndex(I);
            Locals[I] = Local;
            World[I] = Parent < 0 ? Local : Local * World[Parent];
        }
        const FTransform Mount = Rail->GetSocketLocalTransform() * World[Ref.FindBoneIndex(Rail->BoneName)];
        const FVector Offset = Mount.GetRotation().RotateVector(FVector(-1.2*Back, 3.4*Miss, -1.8*Back))*Units;
        for (int32 I=0; I<Count; ++I)
        {
            const int32 Parent = Ref.GetParentIndex(I);
            if (!Tracked[I] && !(Moving[I] && (Parent < 0 || !Moving[Parent]))) continue;
            auto Local = Locals[I];
            if (Moving[I] && (Parent < 0 || !Moving[Parent]))
                Local.AddToTranslation(Parent < 0 ? Offset : World[Parent].InverseTransformVector(Offset));
            Keys[I].P.Add(FVector3f(Local.GetTranslation()));
            Keys[I].R.Add(FQuat4f(Local.GetRotation().GetNormalized()));
            Keys[I].S.Add(FVector3f(Local.GetScale3D()));
        }
    }
    auto& Controller = Variant->GetController();
    IAnimationDataController::FScopedBracket Bracket(Controller, NSLOCTEXT("Crossroads", "HandlingMiss", "Animate reload correction"), false);
    for (int32 I=0; I<Count; ++I)
    {
        if (!Keys[I].P.Num()) continue;
        const FName Name = Ref.GetBoneName(I);
        if (!Tracked[I]) Controller.AddBoneCurve(Name, false);
        if (!Controller.SetBoneTrackKeys(Name, Keys[I].P, Keys[I].R, Keys[I].S, false)) return false;
    }
    return true;
}

bool UCrossroadsWorldBake::BakePalmMarker(USkeletalMesh* Rig, FName Wrist, FName Marker)
{
    if (!Rig || !Rig->GetImportedModel() || Rig->GetImportedModel()->LODModels.IsEmpty()) return false;
    auto* Existing = Rig->FindSocket(Marker);
    if (Existing && Existing->BoneName == Wrist) return true;
    const auto& Ref = Rig->GetRefSkeleton();
    const int32 Joint = Ref.FindBoneIndex(Wrist);
    if (Joint == INDEX_NONE) return false;
    FVector Sum(0.);
    double Total = 0.;
    for (const auto& Section : Rig->GetImportedModel()->LODModels[0].Sections)
    {
        if (!Rig->GetMaterials().IsValidIndex(Section.MaterialIndex)) continue;
        const auto& Material = Rig->GetMaterials()[Section.MaterialIndex];
        const FString Name = Material.MaterialSlotName.ToString()+GetNameSafe(Material.MaterialInterface.Get());
        if (!Name.Contains(TEXT("Gloves"))) continue;
        for (const auto& Vertex : Section.SoftVertices)
        {
            for (int32 Influence=0; Influence<MAX_TOTAL_INFLUENCES && Vertex.InfluenceWeights[Influence]; ++Influence)
            {
                const int32 Bone = Section.BoneMap[Vertex.InfluenceBones[Influence]];
                if (Bone != Joint) continue;
                const double Weight = Vertex.InfluenceWeights[Influence];
                Sum += FVector(Vertex.Position)*Weight;
                Total += Weight;
            }
        }
    }
    if (!Total) return false;
    auto* Socket = Existing ? const_cast<USkeletalMeshSocket*>(Existing) : NewObject<USkeletalMeshSocket>(Rig);
    Socket->SocketName = Marker;
    Socket->BoneName = Wrist;
    Socket->RelativeLocation = FTransform(Rig->GetComposedRefPoseMatrix(Joint)).InverseTransformPosition(Sum/Total);
    if (!Existing) Rig->GetMeshOnlySocketList().Add(Socket);
    Rig->PostEditChange();
    Rig->MarkPackageDirty();
    return true;
}
