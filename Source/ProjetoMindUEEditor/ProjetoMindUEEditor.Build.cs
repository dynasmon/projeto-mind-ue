using UnrealBuildTool;

/** Só no editor: importação dos dados do jogo original e os testes que comparam o projeto com eles. */
public class ProjetoMindUEEditor : ModuleRules
{
	public ProjetoMindUEEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// cada .cpp sozinho: juntos, os nomes que só valem dentro de um arquivo se chocariam
		bUseUnity = false;

		// Permite incluir a partir da raiz do módulo: "Import/MindJson.h"
		PublicIncludePaths.Add("ProjetoMindUEEditor");

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "UnrealEd", "ProjetoMindUE" });
		PrivateDependencyModuleNames.AddRange(new string[] { "AssetRegistry", "BSPUtils", "EnhancedInput", "ImageCore", "InputCore", "Json", "MeshDescription", "NavigationSystem", "PhysicsUtilities", "SkeletalMeshDescription", "SkeletalMeshUtilitiesCommon", "StaticMeshDescription", "TargetPlatform" });
	}
}
