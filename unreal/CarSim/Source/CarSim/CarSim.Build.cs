using UnrealBuildTool;
public class CarSim : ModuleRules {
    public CarSim(ReadOnlyTargetRules Target) : base(Target) {
        PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","InputCore","ChaosVehicles","PhysicsCore","AnimGraphRuntime","Json","JsonUtilities","AssetRegistry"});
        PrivateDependencyModuleNames.AddRange(new[]{"RenderCore","RHI","Slate","SlateCore","Chaos","ChaosVehiclesCore","AudioMixer","NonRealtimeAudioRenderer","AudioMixerCore","SignalProcessing","ProceduralMeshComponent"});
        if (Target.Platform == UnrealTargetPlatform.Win64)
            PublicSystemLibraries.AddRange(new[] { "dinput8.lib", "dxguid.lib" });
    }
}
