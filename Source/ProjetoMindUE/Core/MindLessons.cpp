#include "Core/MindLessons.h"

#include "Algo/Count.h"
#include "Combat/MindCombat.h"
#include "Combat/MindEclipse.h"
#include "Combat/MindRequiem.h"
#include "Combat/MindTarget.h"
#include "Core/MindMatch.h"
#include "Core/MindScore.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Engine/World.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

namespace
{
	/** Andando mais devagar que isto, em cm/s, ainda não é explorar. */
	constexpr double Walking = 60.0;
	constexpr int32 JuggleHits = 3;
	constexpr int32 AreaTargets = 2;
	constexpr int32 FocusCount = 3;
	/** A classificação S. */
	constexpr int32 RankS = 5;
}

void UMindLessons::Follow(AMindHero& InHero)
{
	Hero = &InHero;
	Hero->OnFootstep.AddWeakLambda(this, [this](int32, const FVector&)
	{
		const UMindHeroMovement& Movement = Hero->Movement();
		if (Movement.IsMovingOnGround() && Movement.GetState() != EMindPlayerState::Dash && !Hero->IsShowcase() && Hero->GetVelocity().Size2D() >= Walking)
		{
			Complete(TEXT("move"));
		}
	});
	Hero->OnJumped.AddWeakLambda(this, [this](EMindJump Kind)
	{
		if (Kind != EMindJump::Ground)
		{
			Complete(Kind == EMindJump::Wall ? TEXT("wall") : TEXT("double"));
		}
	});
	Hero->OnDashed.AddWeakLambda(this, [this] { Complete(TEXT("dash")); });
	Hero->Combat().OnAttackStarted.AddUObject(this, &UMindLessons::HandleAttack);
	Hero->Combat().OnHit.AddUObject(this, &UMindLessons::HandleHit);
	Hero->Requiem().OnBeat.AddWeakLambda(this, [this](EMindRequiemBeat Beat, const FVector&, const FVector&)
	{
		if (Beat == EMindRequiemBeat::Started)
		{
			Complete(TEXT("special"));
		}
	});
	Hero->Eclipse().OnBeat.AddWeakLambda(this, [this](EMindEclipseBeat Beat, int32)
	{
		if (Beat == EMindEclipseBeat::Started)
		{
			Complete(TEXT("special"));
		}
	});
	UMindScore::Get(*GetWorld()).OnRankUp.AddWeakLambda(this, [this](int32 Rank)
	{
		if (Rank >= RankS)
		{
			Complete(TEXT("rank"));
		}
	});
	UMindMatch::Get(*GetWorld()).OnScene.AddWeakLambda(this, [this](EMindScene) { Reset(); });
}

const TArray<FMindTask>& UMindLessons::GetTasks() const
{
	return MindData::Rules().Style.Tasks[Hero->GetHeroClass()].Tasks;
}

int32 UMindLessons::CountDone() const
{
	return static_cast<int32>(Algo::CountIf(GetTasks(), [this](const FMindTask& Task) { return IsDone(Task.Id); }));
}

void UMindLessons::Reset()
{
	Done.Reset();
	Struck.Reset();
	Foci.Reset();
	Cast = NAME_None;
	AirHits = 0;
	OnReset.Broadcast();
}

void UMindLessons::Complete(FName Id)
{
	if (UMindMatch::Get(*GetWorld()).GetScene() == EMindScene::Practice && !IsDone(Id) && GetTasks().ContainsByPredicate([Id](const FMindTask& Task) { return Task.Id == Id; }))
	{
		Done.Add(Id);
		OnDone.Broadcast(Id);
	}
}

void UMindLessons::HandleAttack(const FMindAttack& Attack)
{
	const UMindWeaponData& Weapon = Hero->GetWeapon();
	const bool bMage = Hero->IsMage();
	if (Weapon.IsStarter(Attack))
	{
		Complete(bMage ? TEXT("m_starter") : TEXT("starter"));
	}
	else if (Weapon.IsComboEnd(Attack))
	{
		Complete(bMage ? TEXT("m_combo") : TEXT("combo"));
	}
	if (bMage)
	{
		Cast = NAME_None;
		Foci.Add(Weapon.Id);
		if (Foci.Num() >= FocusCount)
		{
			Complete(TEXT("m_focus"));
		}
	}
}

void UMindLessons::HandleHit(const FMindHit& Hit)
{
	AirHits = Hit.bAirborne ? AirHits + 1 : 0;
	if (AirHits >= JuggleHits)
	{
		Complete(TEXT("juggle"));
	}
	if (Hit.bKilled)
	{
		Complete(TEXT("kill"));
	}
	if (Hit.Attack == TEXT("launcher"))
	{
		Complete(TEXT("launch"));
	}
	else if (Hit.Attack == TEXT("wave"))
	{
		Complete(TEXT("wave"));
	}
	if (Hit.Kind == EMindHitKind::Gun)
	{
		Complete(Hero->IsMage() ? TEXT("m_shoot") : TEXT("shoot"));
		return;
	}
	if (Hit.Attack != Cast)
	{
		Cast = Hit.Attack;
		Struck.Reset();
	}
	Struck.Add(Hit.Target);
	if (Struck.Num() >= AreaTargets)
	{
		Complete(TEXT("m_area"));
	}
}
