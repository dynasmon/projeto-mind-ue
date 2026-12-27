using UnrealBuildTool;

public class ProjetoMindUE : ModuleRules
{
	public ProjetoMindUE(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Permite incluir a partir da raiz do módulo: "Data/MindUnits.h"
		PublicIncludePaths.Add("ProjetoMindUE");

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "EnhancedInput", "InputCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "AudioMixer", "Json", "NavigationSystem", "RenderCore", "RHI", "Slate", "SlateCore" });
	}
}
