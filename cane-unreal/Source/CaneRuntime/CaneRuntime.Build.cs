using UnrealBuildTool;
using System;
using System.IO;

public class CaneRuntime : ModuleRules
{
    public CaneRuntime(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bEnableExceptions = true;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "UMG" });
        PrivateDependencyModuleNames.AddRange(new[] { "Slate", "SlateCore", "RenderCore", "RHI", "Projects" });
        string Parent = Path.GetFullPath(Path.Combine(ModuleDirectory, "../../.."));
        string SiblingCore = Path.Combine(Parent, "cane-core");
        string CoreRoot = Environment.GetEnvironmentVariable("CANE_CORE_ROOT")
            ?? (Directory.Exists(SiblingCore) ? SiblingCore : Path.Combine(Parent, "cane-cpp", "cane-core"));
        PublicSystemIncludePaths.Add(Path.Combine(CoreRoot, "include"));
        string Library = Environment.GetEnvironmentVariable("CANE_CORE_LIBRARY")
            ?? Path.GetFullPath(Path.Combine(ModuleDirectory, "../../Binaries/ThirdParty", Target.Platform.ToString(),
                Target.Platform == UnrealTargetPlatform.Win64 ? "cane_core.lib" : "libcane_core.a"));
        PublicAdditionalLibraries.Add(Library);
    }
}
