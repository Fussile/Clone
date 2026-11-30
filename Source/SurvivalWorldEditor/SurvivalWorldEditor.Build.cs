using UnrealBuildTool;

public class SurvivalWorldEditor : ModuleRules
{
    public SurvivalWorldEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Water", "GeometryCore" });
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "Landscape", "Foliage", "UnrealEd",
            "AssetRegistry", "MeshDescription", "StaticMeshDescription" });
    }
}
