#include "ProjetoMindUE.h"

#include "Data/MindData.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogMind);

class FProjetoMindUEModule : public FDefaultGameModuleImpl
{
public:
	virtual void ShutdownModule() override { MindData::Release(); }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FProjetoMindUEModule, ProjetoMindUE, "ProjetoMindUE");
