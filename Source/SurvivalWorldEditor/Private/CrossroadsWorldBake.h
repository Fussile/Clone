#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "CrossroadsWorldBake.generated.h"

class USkeletalMesh;
class UAnimSequence;

class AActor;
class ALandscape;
class UMaterialExpression;
class UMaterialInterface;
class UStaticMesh;

UCLASS()
class UCrossroadsWorldBake : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category = "Crossroads World Bake")
    static bool ConnectBladeLighting(UMaterialExpression* Transmission, UMaterialExpression* Wind);

    UFUNCTION(BlueprintCallable, Category = "Crossroads World Bake")
    static bool BakeRegionalRelief(ALandscape* Terrain, int32 Resolution, const FString& DeltaFile, const FString& MergedFile);

    UFUNCTION(BlueprintCallable, Category = "Crossroads World Bake")
    static bool ImportTerrain(const FString& HeightFile, int32 Resolution, FVector Scale, UMaterialInterface* GroundMaterial);

    UFUNCTION(BlueprintCallable, Category = "Crossroads World Bake")
    static bool ConfigureWaterSpline(AActor* Body, const TArray<FVector>& WorldPoints, const TArray<float>& DepthsCm, float WidthCm);

    UFUNCTION(BlueprintCallable, Category = "Crossroads World Bake")
    static bool SetStaticMeshCollision(UStaticMesh* Mesh);

    UFUNCTION(BlueprintCallable, Category = "Crossroads World Bake")
    static bool RebuildFastBuiltMesh(UStaticMesh* Mesh);

    UFUNCTION(BlueprintCallable, Category = "Crossroads Weapon Bake")
    static bool BakePalmMarker(USkeletalMesh* Rig, FName Wrist, FName Marker);
    UFUNCTION(BlueprintCallable, Category = "Crossroads Weapon Bake")
    static bool BakeHandlingMiss(USkeletalMesh* Rig, UAnimSequence* Source, UAnimSequence* Variant,
        const TArray<FName>& MovingBones, float ContactFraction, float WeaponLength);
    UFUNCTION(BlueprintCallable, Category = "Crossroads Weapon Bake")
    static bool PrepareOpticWindow(UStaticMesh* Optic);
    UFUNCTION(BlueprintCallable, Category = "Crossroads World Bake")
    static bool PrepareWeaponMounts(UObject* WeaponMesh, bool bPistol);
    UFUNCTION(BlueprintCallable, Category = "Crossroads Weapon Bake")
    static bool PrepareFieldMounts(UStaticMesh* WorldModel, USkeletalMesh* AnimatedModel);

    UFUNCTION(BlueprintCallable, Category = "Crossroads World Bake")
    static TArray<UMaterialInterface*> GetLandmarkMaterials(AActor* Source);

    UFUNCTION(BlueprintCallable, Category = "Crossroads World Bake")
    static bool CopyLandmarkSkin(AActor* Target, AActor* Source, FVector Dimensions,
        double EntryWidth, double EntryHeight,
        const TMap<UMaterialInterface*, UMaterialInterface*>& Finishes, UMaterialInterface* DefaultFinish);

    UFUNCTION(BlueprintCallable, Category = "Crossroads World Bake")
    static UStaticMesh* CreateRoadMesh(const FString& PackagePath, const TArray<FVector>& Positions,
        const TArray<FVector2D>& UVs, const TArray<int32>& Indices, UMaterialInterface* Material);
};
