using UnrealBuildTool;

public class SurvivalWorldEditor : ModuleRules
{
    public SurvivalWorldEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.Add("Water");
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "Landscape", "UnrealEd",
            "AssetRegistry", "MeshDescription", "StaticMeshDescription" });
    }
}
