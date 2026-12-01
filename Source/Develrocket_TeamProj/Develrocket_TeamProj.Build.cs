// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class Develrocket_TeamProj : ModuleRules
{
	public Develrocket_TeamProj(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		
		PublicIncludePaths.AddRange(new string[] {"Develrocket_TeamProj"});
		
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", 
			"CoreUObject", 
			"Engine", 
			"InputCore", 
			"EnhancedInput", 
			"UMG",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"AIModule",
			"MoviePlayer"
		});

		PublicDependencyModuleNames.Add("PCG");
		PrivateDependencyModuleNames.Add("Niagara");
		PrivateDependencyModuleNames.Add("RHI");
		PrivateDependencyModuleNames.Add("DeveloperSettings");
		PrivateDependencyModuleNames.Add("AudioModulation");
		PrivateDependencyModuleNames.AddRange(new string[] { "NavigationSystem" });
		PrivateDependencyModuleNames.AddRange(new string[] { "LevelSequence", "MovieScene", "CinematicCamera" });
		// 로비 시작 컷신 카메라 흔들림 (Perlin 노이즈 패턴)
		PrivateDependencyModuleNames.Add("EngineCameras");

		// Uncomment if you are using Slate UI
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "ApplicationCore" });
		
		//  Uncomment if you are using online features
		PrivateDependencyModuleNames.AddRange(new string[]{"OnlineSubsystem", "OnlineSubsystemUtils", "CoreOnline"}); ;

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
