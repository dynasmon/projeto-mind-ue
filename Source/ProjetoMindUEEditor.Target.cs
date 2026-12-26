using UnrealBuildTool;

public class ProjetoMindUEEditorTarget : TargetRules
{
	public ProjetoMindUEEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.AddRange(new string[] { "ProjetoMindUE", "ProjetoMindUEEditor" });
	}
}
