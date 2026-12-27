#include "Core/MindGameMode.h"

#include "Combat/MindDummy.h"
#include "Core/MindLoading.h"
#include "Core/MindMatch.h"
#include "Core/MindPresentation.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Horde/MindHorde.h"
#include "Player/MindHero.h"
#include "Player/MindPlayerController.h"
#include "UI/MindHud.h"
#include "World/MindDummySpawn.h"

AMindGameMode::AMindGameMode()
{
	DefaultPawnClass = AMindHero::StaticClass();
	PlayerControllerClass = AMindPlayerController::StaticClass();
	HUDClass = AMindHud::StaticClass();
}

void AMindGameMode::StartPlay()
{
	UMindPresentation& Presentation = *GetWorld()->GetSubsystem<UMindPresentation>();
	UMindMatch& Match = UMindMatch::Get(*GetWorld());
	for (const AMindDummySpawn* Spawn : TActorRange<AMindDummySpawn>(GetWorld()))
	{
		const FTransform Place(Spawn->GetActorRotation(), Spawn->GetActorLocation());
		AMindDummy* Dummy = GetWorld()->SpawnActorDeferred<AMindDummy>(AMindDummy::StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Dummy->Setup(Spawn->Model, Spawn->Hp);
		Dummy->FinishSpawning(Place);
		Presentation.Follow(*Dummy);
		// na luta de verdade os bonecos saem do caminho
		Match.OnScene.AddWeakLambda(Dummy, [Dummy](EMindScene Scene) { Dummy->SetPresent(Scene == EMindScene::Practice); });
	}
	Super::StartPlay();
	UMindHorde& Horde = UMindHorde::Get(*GetWorld());
	// os testes montam o mundo sem herói, e lá só as regras interessam
	if (AMindHero* Hero = Horde.GetHero())
	{
		Presentation.Follow(*Hero);
		Presentation.Follow(Horde);
		Match.Setup(*Hero);
	}
	UMindLoading& Loading = *GetWorld()->GetSubsystem<UMindLoading>();
	Loading.OnOver.AddUObject(&Presentation, &UMindPresentation::StartAmbience);
	Loading.Begin();
}
