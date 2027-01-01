#include "ProjetoMindUE.h"

#include "Data/MindData.h"
#include "Modules/ModuleManager.h"
#include "Player/MindPads.h"

DEFINE_LOG_CATEGORY(LogMind);

class FProjetoMindUEModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override { MindPads::Register(); }
	virtual void ShutdownModule() override
	{
		MindPads::Unregister();
		MindData::Release();
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FProjetoMindUEModule, ProjetoMindUE, "ProjetoMindUE");
