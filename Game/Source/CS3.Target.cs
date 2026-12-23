using UnrealBuildTool;

public class CS3Target : TargetRules
{
    public CS3Target(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        ExtraModuleNames.Add("CS3");
    }
}
