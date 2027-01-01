using UnrealBuildTool;

public class ProjetoMindUE : ModuleRules
{
	public ProjetoMindUE(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// cada .cpp sozinho: juntos, os nomes que só valem dentro de um arquivo se chocariam
		bUseUnity = false;

		// Permite incluir a partir da raiz do módulo: "Data/MindUnits.h"
		PublicIncludePaths.Add("ProjetoMindUE");

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "EnhancedInput", "InputCore", "InputDevice" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ApplicationCore", "AudioMixer", "Json", "MetasoundEngine", "MetasoundFrontend", "NavigationSystem", "PhysicsCore", "RenderCore", "RHI", "Slate", "SlateCore" });
		// os controles de PlayStation são lidos direto do Windows (Player/MindPads)
		PublicSystemLibraries.AddRange(new string[] { "cfgmgr32.lib", "hid.lib" });
	}
}
