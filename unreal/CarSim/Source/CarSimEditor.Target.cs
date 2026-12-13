using UnrealBuildTool;
public class CarSimEditorTarget : TargetRules {
    public CarSimEditorTarget(TargetInfo Target) : base(Target) {
        Type=TargetType.Editor; DefaultBuildSettings=BuildSettingsVersion.V7;
        IncludeOrderVersion=EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("CarSim");
    }
}
