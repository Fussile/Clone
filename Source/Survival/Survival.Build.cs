using UnrealBuildTool;

public class Survival : ModuleRules
{
    public Survival(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.Add("Water");
        PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "InputCore" });
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
    }
}
