#include "Core/MindMatch.h"

#include "Combat/MindCombat.h"
#include "Core/MindOptions.h"
#include "Core/MindRecords.h"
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
	/** Quem venceu não apanha mais enquanto o resultado não abre. */
	constexpr double VictoryShield = 60.0;
	/** Segundos até a câmera sair da primeira tela, e para onde o herói olha ao começar. */
	constexpr double GlideTime = 1.5;
	constexpr double StartPitch = -7.0;
}

void UMindMatch::Setup(AMindHero& InHero)
{
	Hero = &InHero;
	Start = Hero->GetFeet();
	StartYaw = Hero->GetActorRotation().Yaw;
	Level = MindOptions::Get().HordeDifficulty;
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
	Hero->SetShowcase(false);
	Hero->Revive();
	Hero->PlaceAt(Start, StartYaw);
	Hero->View.Pitch = StartPitch;
	if (const APlayerController* Player = Cast<APlayerController>(Hero->GetController()))
	{
		AMindCameraManager& Camera = *CastChecked<AMindCameraManager>(Player->PlayerCameraManager);
		if (Camera.GetMode() == EMindCameraMode::Menu)
		{
			Camera.SetMode(EMindCameraMode::Follow, GlideTime);
		}
		else
		{
			Camera.SetMode(EMindCameraMode::Follow, 0.0);
			Camera.Snap();
		}
	}
	GetWorld()->GetSubsystem<UMindFx>()->Clear();
}

void UMindMatch::Menu()
{
	Reset();
	Hero->bControlEnabled = false;
	Hero->SetShowcase(true);
	if (const APlayerController* Player = Cast<APlayerController>(Hero->GetController()))
	{
		CastChecked<AMindCameraManager>(Player->PlayerCameraManager)->SetMode(EMindCameraMode::Menu, 0.0);
	}
	Go(EMindScene::Menu);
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
	UMindScore& Score = UMindScore::Get(*GetWorld());
	Score.bRunning = false;
	Hero->Invulnerable = bVictory ? VictoryShield : Hero->Invulnerable;
	MindRecords::Add(Level, { UMindHorde::Get(*GetWorld()).GetCleared(), bVictory, Score.Time, Hero->Combat().GetBestCombo() });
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
