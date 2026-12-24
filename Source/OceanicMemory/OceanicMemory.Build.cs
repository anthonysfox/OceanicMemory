// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

using UnrealBuildTool;

public class OceanicMemory : ModuleRules
{
	public OceanicMemory(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "AudioMixer", "InputCore", "EnhancedInput" });

		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "RHI", "Renderer", "Sockets", "Json", "ApplicationCore", "Slate", "SlateCore" });
		// For the inputs handed to a view extension before post processing.
		PrivateIncludePaths.Add(System.IO.Path.Combine(GetModuleDirectory("Renderer"), "Internal"));

		// Only the import commandlet uses these.
		if (Target.bBuildEditor) PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "MeshDescription", "StaticMeshDescription", "AssetRegistry", "ImageCore" });
	}
}
