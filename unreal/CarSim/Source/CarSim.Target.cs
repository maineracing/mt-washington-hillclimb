using UnrealBuildTool;
public class CarSimTarget : TargetRules {
    public CarSimTarget(TargetInfo Target) : base(Target) {
        Type=TargetType.Game; DefaultBuildSettings=BuildSettingsVersion.V7;
        IncludeOrderVersion=EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("CarSim");
    }
}
