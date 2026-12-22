using UnrealBuildTool;
public class Malediction : ModuleRules
{
    public Malediction(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "ApplicationCore", "Json", "JsonUtilities", "RenderCore", "RHI", "Slate", "SlateCore", "AudioMixer" });
        PrivateDependencyModuleNames.AddRange(new string[] { "ImageCore", "ImageWrapper" });
    }
}
