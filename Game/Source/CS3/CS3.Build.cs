using UnrealBuildTool;

public class CS3 : ModuleRules
{
    public CS3(ReadOnlyTargetRules target) : base(target)
    {
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "RenderCore", "RHI" });
    }
}
