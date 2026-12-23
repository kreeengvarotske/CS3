using UnrealBuildTool;

public class CS3EditorTarget : TargetRules
{
    public CS3EditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        ExtraModuleNames.Add("CS3");
    }
}
