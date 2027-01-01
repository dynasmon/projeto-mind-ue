#include "Core/MindLoading.h"

#include "ContentStreaming.h"
#include "Core/MindMatch.h"
#include "Core/MindMath.h"
#include "Core/MindVideo.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fx/MindCasings.h"
#include "Fx/MindFx.h"
#include "GameFramework/PlayerController.h"
#include "Horde/MindHorde.h"
#include "Misc/App.h"
#include "Player/MindCameraManager.h"
#include "Player/MindHero.h"
#include "ProjetoMindUE.h"
#include "ShaderPipelineCache.h"

namespace
{
	/** Quantas direções a câmera olha, e quadros em cada uma. */
	constexpr int32 Looks = 5;
	constexpr int32 FramesPerLook = 6;
	/** Quadros até o Lumen, as sombras e o TSR assentarem. */
	constexpr int32 SettleFrames = 60;
	/** Os pedidos de shader chegam aos poucos: a fila só acabou depois de tantos quadros vazia. */
	constexpr int32 QuietFrames = 8;
	/** Segundos em cada etapa. Passou disso, o jogo abre assim mesmo. */
	constexpr double Patience = 150.0;
	constexpr double StreamPatience = 6.0;
	constexpr double FadeTime = 0.6;
	/** Pausa entre os quadros da tela parada: o processador fica para os shaders. */
	constexpr float Rest = 0.012f;
	/** Com esta demora, vale explicar ao jogador. */
	constexpr double LongWait = 2.5;
	/** Fração da barra em que cada etapa termina. */
	constexpr double ShadersDone = 0.86;
	constexpr double ShowDone = 0.93;
}

void UMindLoading::Begin()
{
	Hero = UMindHorde::Get(*GetWorld()).GetHero();
	if (!Hero)
	{
		return;
	}
	Hero->bControlEnabled = false;
	View = Hero->View;
	Cover = 1.0;
	Shown = Goal = 0.0;
	for (const TCHAR* Id : { TEXT("Hero"), TEXT("Goblin"), TEXT("Ork"), TEXT("Portal"), TEXT("Weapons"), TEXT("Dummies"), TEXT("Fx"), TEXT("Sounds"), TEXT("Ui") })
	{
		MindData::Catalog(Id);
	}
	UMindHorde::Get(*GetWorld()).Prepare();
	Go(EStage::Shaders);
	Look(View.Yaw);
}

bool UMindLoading::IsFirstTime() const
{
	return Stage == EStage::Shaders && Clock > LongWait;
}

void UMindLoading::Go(EStage Next)
{
	UE_LOGF(LogMind, Log, "Carregamento: etapa %d em %.2f s e %d quadros, até %d shaders na fila", static_cast<int32>(Stage), Clock, Frames, Most);
	Stage = Next;
	Clock = 0.0;
	Frames = Quiet = 0;
	DrawWorld(Stage != EStage::Shaders);
}

void UMindLoading::DrawWorld(bool bDraw) const
{
	if (UGameViewportClient* Screen = GetWorld()->GetGameViewport())
	{
		Screen->bDisableWorldRendering = !bDraw;
	}
}

void UMindLoading::Look(double Yaw)
{
	Hero->View = FRotator(View.Pitch, Yaw, 0.0);
	if (const APlayerController* Player = Cast<APlayerController>(Hero->GetController()))
	{
		CastChecked<AMindCameraManager>(Player->PlayerCameraManager)->Snap();
	}
	const FVector Ahead = FRotator(0.0, Yaw, 0.0).Vector();
	const FVector Front = Hero->GetFeet() + Ahead * 150.0 + FVector(0.0, 0.0, 90.0);
	UMindFx& Fx = *GetWorld()->GetSubsystem<UMindFx>();
	Fx.WarmUp(Front);
	for (const EMindHeroClass Class : { EMindHeroClass::Warrior, EMindHeroClass::Mage })
	{
		Fx.Ghost(Hero->GetParts(Class), FLinearColor::White, 0.2);
	}
	GetWorld()->GetSubsystem<UMindCasings>()->Drop(Front, FVector::ZeroVector);
	UMindHorde::Get(*GetWorld()).Parade(Hero->GetFeet(), Yaw);
}

void UMindLoading::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Real = FApp::GetDeltaTime();
	const int32 Pending = FShaderPipelineCache::NumPrecompilesRemaining();
	Clock += Real;
	++Frames;
	Quiet = Pending > 0 ? 0 : Quiet + 1;
	Most = FMath::Max(Most, Pending);
	const bool bShadersReady = Quiet >= QuietFrames || Clock > Patience;
	switch (Stage)
	{
	case EStage::Shaders:
		// a fila cresce no começo; a barra só anda para a frente
		Goal = FMath::Max(Goal, ShadersDone * (1.0 - static_cast<double>(Pending) / Most));
		if (bShadersReady)
		{
			Go(EStage::Show);
		}
		else
		{
			FPlatformProcess::Sleep(Rest);
		}
		break;
	case EStage::Show:
	{
		const int32 Turn = (Frames - 1) / FramesPerLook;
		Goal = FMath::Lerp(ShadersDone, ShowDone, FMath::Min(1.0, static_cast<double>(Turn) / Looks));
		if (Turn < Looks)
		{
			if ((Frames - 1) % FramesPerLook == 0)
			{
				Look(View.Yaw + 360.0 / Looks * Turn);
			}
		}
		else if (bShadersReady)
		{
			GetWorld()->GetSubsystem<UMindFx>()->Clear();
			GetWorld()->GetSubsystem<UMindCasings>()->Clear();
			UMindHorde::Get(*GetWorld()).EndParade();
			Hero->View = View;
			CastChecked<AMindCameraManager>(CastChecked<APlayerController>(Hero->GetController())->PlayerCameraManager)->Snap();
			if (bToMenu)
			{
				UMindMatch::Get(*GetWorld()).Menu();
			}
			Go(EStage::Settle);
		}
		break;
	}
	case EStage::Settle:
	{
		FStreamingManagerCollection& Streaming = IStreamingManager::Get();
		const bool bTexturesReady = !Streaming.IsTextureStreamingEnabled() || Streaming.GetTextureStreamingManager().GetNumWantingResources() == 0 || Clock > StreamPatience;
		Goal = FMath::Lerp(ShowDone, 1.0, FMath::Min(1.0, static_cast<double>(Frames) / SettleFrames));
		if (Frames >= SettleFrames && bTexturesReady && MindVideo::Tune())
		{
			Go(EStage::Over);
			Hero->bControlEnabled = !bToMenu;
			OnOver.Broadcast();
		}
		break;
	}
	case EStage::Over:
		Cover = FMath::Max(0.0, Cover - Real / FadeTime);
		break;
	}
	Shown = MindMath::Approach(Shown, Goal, 9.0, Real);
}

TStatId UMindLoading::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindLoading, STATGROUP_Tickables);
}
