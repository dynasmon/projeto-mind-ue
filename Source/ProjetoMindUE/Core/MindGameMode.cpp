#include "Core/MindGameMode.h"

#include "Combat/MindDummy.h"
#include "Core/MindLoading.h"
#include "Core/MindPresentation.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fx/MindFx.h"
#include "Horde/MindSkirmish.h"
#include "Player/MindCameraManager.h"
#include "Player/MindHero.h"
#include "Player/MindPlayerController.h"
#include "TimerManager.h"
#include "UI/MindHud.h"
#include "World/MindDummySpawn.h"

namespace
{
	/** Do último suspiro até voltar de pé. */
	constexpr float ReturnDelay = 4.5f;
}

AMindGameMode::AMindGameMode()
{
	DefaultPawnClass = AMindHero::StaticClass();
	PlayerControllerClass = AMindPlayerController::StaticClass();
	HUDClass = AMindHud::StaticClass();
}

void AMindGameMode::StartPlay()
{
	UMindPresentation& Presentation = *GetWorld()->GetSubsystem<UMindPresentation>();
	for (const AMindDummySpawn* Spawn : TActorRange<AMindDummySpawn>(GetWorld()))
	{
		const FTransform Place(Spawn->GetActorRotation(), Spawn->GetActorLocation());
		AMindDummy* Dummy = GetWorld()->SpawnActorDeferred<AMindDummy>(AMindDummy::StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Dummy->Setup(Spawn->Model, Spawn->Hp);
		Dummy->FinishSpawning(Place);
		Presentation.Follow(*Dummy);
		// na luta de verdade os bonecos saem do caminho
		GetWorld()->GetSubsystem<UMindSkirmish>()->OnToggled.AddWeakLambda(Dummy, [Dummy](bool bFighting) { Dummy->SetPresent(!bFighting); });
	}
	Super::StartPlay();
	UMindSkirmish& Skirmish = *GetWorld()->GetSubsystem<UMindSkirmish>();
	Skirmish.OnJoined.AddWeakLambda(&Presentation, [&Presentation](AMindEnemy& Enemy) { Presentation.Follow(Enemy); });
	if (AMindHero* Hero = Skirmish.GetHero())
	{
		Presentation.Follow(*Hero);
		Hero->OnDied.AddUObject(this, &AMindGameMode::HandleHeroDied);
		Start = Hero->GetFeet();
		StartYaw = Hero->GetActorRotation().Yaw;
		PlaceAtStart(*Hero);
	}
	UMindLoading& Loading = *GetWorld()->GetSubsystem<UMindLoading>();
	Loading.OnOver.AddUObject(&Presentation, &UMindPresentation::StartAmbience);
	Loading.Begin();
}

void AMindGameMode::PlaceAtStart(AMindHero& Hero) const
{
	Hero.PlaceAt(Start, StartYaw);
	if (const APlayerController* Player = Cast<APlayerController>(Hero.GetController()))
	{
		CastChecked<AMindCameraManager>(Player->PlayerCameraManager)->Snap();
	}
}

/** Sem a tela de resultado, que é da Fase 7: a luta termina e o herói volta ao começo. */
void AMindGameMode::HandleHeroDied()
{
	FTimerHandle Unused;
	GetWorldTimerManager().SetTimer(Unused, FTimerDelegate::CreateWeakLambda(this, [this]
	{
		UMindSkirmish& Skirmish = *GetWorld()->GetSubsystem<UMindSkirmish>();
		Skirmish.Dismiss();
		if (AMindHero* Hero = Skirmish.GetHero())
		{
			Hero->Revive();
			PlaceAtStart(*Hero);
			GetWorld()->GetSubsystem<UMindFx>()->Clear();
		}
	}), ReturnDelay, false);
}
