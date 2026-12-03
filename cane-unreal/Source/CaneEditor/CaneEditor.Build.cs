using UnrealBuildTool;
public class CaneEditor : ModuleRules
{
    public CaneEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "CaneRuntime", "UnrealEd", "AssetRegistry", "AssetTools", "ImageCore" });
    }
}
