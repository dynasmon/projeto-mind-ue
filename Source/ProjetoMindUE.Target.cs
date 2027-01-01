using UnrealBuildTool;

public class ProjetoMindUETarget : TargetRules
{
	public ProjetoMindUETarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("ProjetoMindUE");
		// nas propriedades do executável aparece a versão do jogo, e não a da Unreal
		ConfigCache.ReadHierarchy(ConfigHierarchyType.Game, ProjectFile?.Directory, Platform).GetString("/Script/EngineSettings.GeneralProjectSettings", "ProjectVersion", out string Version);
		BuildVersion = Version;
	}
}
