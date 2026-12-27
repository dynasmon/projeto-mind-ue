#include "Core/MindVideo.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Misc/AutomationTest.h"
#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindVideoTest, "ProjetoMind.Dados.Video", MindGameTestFlags)

/** Os padrões e a meta de `settings.gd`: imagem em 100%, que só desce para segurar 60 quadros por segundo. */
bool FMindVideoTest::RunTest(const FString& Parameters)
{
	const FMindSettingsDefaults& Defaults = MindData::Rules().Settings.Defaults;
	TestEqual(TEXT("imagem na resolução da tela"), Defaults.VideoRenderScale, 1.0f);
	TestTrue(TEXT("resolução dinâmica ligada"), Defaults.bVideoDynamicResolution);
	TestTrue(TEXT("tela cheia"), Defaults.bVideoFullscreen);
	TestTrue(TEXT("sincronia vertical"), Defaults.bVideoVsync);

	TestEqual(TEXT("sem limite: 60 por segundo"), MindVideo::GetGoal(Defaults.VideoFpsLimit), 1000.0 / 60.0, 1e-6);
	TestEqual(TEXT("limite acima de 60 não muda a meta"), MindVideo::GetGoal(144.0), 1000.0 / 60.0, 1e-6);
	TestEqual(TEXT("limite de 30"), MindVideo::GetGoal(30.0), 1000.0 / 30.0, 1e-6);
	return true;
}

#endif
