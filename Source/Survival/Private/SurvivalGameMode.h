#pragma once

#include "GameFramework/GameModeBase.h"
#include "SurvivalBuilding.h"
#include "SurvivalClimate.h"
#include "SurvivalStructure.h"
#include "SurvivalSupplyCrate.h"
#include "SurvivalGameMode.generated.h"

class ASurvivalBuildChunk;
class ASurvivalCharacter;
class ASurvivalZombie;

UCLASS(Config = Game)
class ASurvivalGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ASurvivalGameMode();

    bool AddPlan(const FSurvivalBuildPlacement& Placement);
    void RemovePlan(const FSurvivalPlanTarget& Target);
    bool FinishPlan(const FSurvivalPlanTarget& Target, FSurvivalMaterials& Inventory);
    bool HasReservedCellConflict(const FSurvivalBuildPlacement& Placement, bool bIncludePlans) const;
    bool CanSupport(const FSurvivalBuildPlacement& Placement) const;
    bool BeginAuthoredPrefab(FName PrefabId);
    bool AddAuthoredPiece(const FSurvivalBuildPlacement& Placement);
    void RemoveStructure(int32 Id);
    const FSurvivalMaterials& GetPlannedCost() const { return PlannedCost; }
    int32 GetWorldMinutes() const;
    float GetDayLengthSeconds() const { return FMath::Max(60.0f, DayLengthSeconds); }
    bool SetTimeOfDay(double Hour);
    bool SetSurvivalDay(int32 Day);
    void TriggerHordeTest(ASurvivalCharacter& Player);
    void RegisterScavengeObject(ASurvivalSupplyCrate& Object);
    void UnregisterScavengeObject(ASurvivalSupplyCrate& Object);
    void RememberScavengeObject(FName Id, const FSurvivalScavengeState& State);

protected:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    struct FRegisteredPiece
    {
        TWeakObjectPtr<ASurvivalBuildChunk> Chunk;
        FSurvivalBuildPlacement Placement;
    };

    ASurvivalBuildChunk* FindOrCreateChunk(const FVector& Base);
    bool HasGroundFooting(const FSurvivalBuildPlacement& Placement) const;
    void FindContacts(const FSurvivalBuildPlacement& Placement, TArray<FSurvivalSupportLink>& Supports,
        TArray<FSurvivalSupportLink>& Dependents) const;
    bool HasSupportedContact(const TArray<FSurvivalSupportLink>& Supports) const;
    void RegisterPiece(int32 Id, ASurvivalBuildChunk& Chunk, const FSurvivalBuildPlacement& Placement,
        bool bGrounded, const TArray<FSurvivalSupportLink>& Supports, const TArray<FSurvivalSupportLink>& Dependents);

    UPROPERTY(Transient)
    TMap<FIntPoint, TObjectPtr<ASurvivalBuildChunk>> BuildChunks;

    void WeatherPlayerBase();
    TSet<int32> PlayerBuiltIds;
    double NextWeathering = 0.;
    void UpdateScavengeCycle();
    void RefreshScavengeObject(ASurvivalSupplyCrate& Object) const;

    UPROPERTY(EditDefaultsOnly, Config, Category = "Scavenging", meta = (ClampMin = "1"))
    int32 LootRefreshDays = 3;

    TSet<TWeakObjectPtr<ASurvivalSupplyCrate>> ScavengeObjects;
    TMap<FName, FSurvivalScavengeState> ScavengeState;
    int32 LootCycle = 0;
    int32 LootSeed = 0;

    UPROPERTY(EditDefaultsOnly, Category = "Survival", meta = (ClampMin = "60"))
    float DayLengthSeconds = SurvivalClimate::DaySeconds;

    void UpdateEncounters(ASurvivalCharacter& Player);
    TMap<FName, TWeakObjectPtr<ASurvivalZombie>> AmbientEnemies;
    TSet<FName> ClearedEncounters;
    double NextWildlifeCheck = 0.;
    double NextEncounterCheck = 0.0;
    FSurvivalMaterials PlannedCost;
    FSurvivalStructure Structure;
    TMap<int32, FRegisteredPiece> RegisteredPieces;
    TMap<FIntVector, TArray<int32>> PiecesByCell;
    TSet<FName> InitializedPrefabs;
    int32 NextStructureId = 1;
};
