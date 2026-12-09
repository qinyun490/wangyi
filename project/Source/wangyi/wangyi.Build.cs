// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class wangyi : ModuleRules
{
	public wangyi(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		// GAS（2026-12-02 自 main 并入）：药品/装备防护依赖 GameplayAbilities/GameplayTags/GameplayTasks；
		// AssetRegistry 是我们自己的（运行时查资产），DeveloperSettings 是 RaidLoot/CampCommerce 的设置类需要。
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "UMG", "AIModule", "GameplayAbilities", "GameplayTags", "GameplayTasks", "NavigationSystem", "AssetRegistry", "DeveloperSettings" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "HTTP", "HTTPServer", "Json", "JsonUtilities" });
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "UMGEditor" });
		}

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
