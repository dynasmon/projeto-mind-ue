#include "Core/MindMatch.h"

#include "Combat/MindCombat.h"
#include "Core/MindScore.h"
#include "Core/MindStage.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/World.h"
#include "Fx/MindFx.h"
#include "GameFramework/PlayerController.h"
#include "Horde/MindHorde.h"
#include "Player/MindCameraManager.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"
#include "TimerManager.h"

namespace
{
	/** A cena continua por um instante antes do resultado. */
	constexpr double VictoryDelay = 2.6;
	constexpr double DefeatDelay = 2.2;
	/** No treino, do último suspiro até voltar de pé. */
	constexpr double ReturnDelay = 4.5;
}

void UMindMatch::Setup(AMindHero& InHero)
{
	Hero = &InHero;
	Start = Hero->GetFeet();
	StartYaw = Hero->GetActorRotation().Yaw;
	Hero->OnDied.AddUObject(this, &UMindMatch::HandleHeroDied);
	Hero->OnLost.AddWeakLambda(this, [this]
	{
		Hero->Movement().StopMovementImmediately();
		Hero->PlaceAt(Start, StartYaw);
	});
	UMindHorde& Horde = UMindHorde::Get(*GetWorld());
	Horde.OnVictory.AddUObject(this, &UMindMatch::HandleOver, true);
	Horde.OnDefeat.AddUObject(this, &UMindMatch::HandleOver, false);
	Reset();
}

void UMindMatch::Go(EMindScene Next)
{
	Scene = Next;
	OnScene.Broadcast(Scene);
}

void UMindMatch::Later(double Seconds, TFunction<void()> Do)
{
	FTimerHandle Unused;
	GetWorld()->GetTimerManager().SetTimer(Unused, FTimerDelegate::CreateWeakLambda(this, [this, Now = Run, Do = MoveTemp(Do)]
	{
		if (Now == Run)
		{
			Do();
		}
	}), Seconds, false);
}

void UMindMatch::Reset()
{
	++Run;
	bWon = false;
	UMindHorde::Get(*GetWorld()).Stop();
	UMindStage::Get(*GetWorld()).Reset();
	UMindScore::Get(*GetWorld()).Reset();
	Hero->Revive();
	Hero->PlaceAt(Start, StartYaw);
	if (const APlayerController* Player = Cast<APlayerController>(Hero->GetController()))
	{
		CastChecked<AMindCameraManager>(Player->PlayerCameraManager)->Snap();
	}
	GetWorld()->GetSubsystem<UMindFx>()->Clear();
}

void UMindMatch::Practice()
{
	Reset();
	Hero->bControlEnabled = true;
	Go(EMindScene::Practice);
}

void UMindMatch::Fight(int32 InLevel, int32 Seed)
{
	Reset();
	Level = InLevel;
	Hero->bControlEnabled = true;
	UMindScore::Get(*GetWorld()).bRunning = true;
	Go(EMindScene::Fight);
	UMindHorde::Get(*GetWorld()).Start(Level, Seed);
}

void UMindMatch::FightAgain()
{
	Fight(Level);
}

int32 UMindMatch::GetGrade() const
{
	return UMindScore::Get(*GetWorld()).GetGrade(bWon, Hero->Combat().GetBestCombo(), Hero->GetMaxHp(), MindData::Rules().Horde.Ranks[Level].Par);
}

void UMindMatch::HandleOver(bool bVictory)
{
	bWon = bVictory;
	UMindScore::Get(*GetWorld()).bRunning = false;
	Later(bVictory ? VictoryDelay : DefeatDelay, [this]
	{
		Hero->bControlEnabled = false;
		Go(EMindScene::Result);
	});
}

void UMindMatch::HandleHeroDied()
{
	if (Scene == EMindScene::Practice)
	{
		Later(ReturnDelay, [this] { Practice(); });
	}
}
