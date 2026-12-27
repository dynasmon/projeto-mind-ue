#include "Misc/App.h"
#include "Modules/ModuleManager.h"
#include "UnrealEdMisc.h"

class FProjetoMindUEEditorModule : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override
	{
		// os testes abrem o registro de mensagens num editor sem janela. Ao sair, ele gravaria esse arranjo de janelas,
		// que é um só para todos os projetos de quem usa este computador
		if (FApp::IsUnattended() && !IsRunningCommandlet())
		{
			FUnrealEdMisc::Get().AllowSavingLayoutOnClose(false);
		}
	}
};

IMPLEMENT_MODULE(FProjetoMindUEEditorModule, ProjetoMindUEEditor)
