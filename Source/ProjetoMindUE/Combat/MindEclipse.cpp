#include "Combat/MindEclipse.h"

#include "Combat/MindCombat.h"
#include "Combat/MindTarget.h"
#include "Core/MindMath.h"
#include "Core/MindStage.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/World.h"
#include "Player/MindHero.h"
#include "Player/MindHeroAnim.h"

namespace
{
	const FVector Up = FVector::UpVector;
	/** A cor quase some, e volta depois do fim. */
	constexpr double NoirIn = 0.35;
	constexpr double NoirMost = 0.85;
	/** Os inimigos ficam a 30% da velocidade. */
	constexpr double SlowTime = 0.30;
	constexpr double SlowIn = 0.3;
	constexpr double RiseTime = 0.7;
	constexpr double FloatFrom = 1.2;
	constexpr int32 BellCount = 3;
	constexpr double BellFrom = 0.25;
	constexpr double BellGap = 0.95;
	/** Um anel alcança quem está até esta distância além dos pináculos. */
	constexpr double RingReach = 200.0;
	constexpr double RingLift = 500.0;
	constexpr double PullReach = 200.0;
	constexpr double PullSpeed = 1300.0;
	/** 13 passos de 1/60 s no original. */
	constexpr double PullGap = 13.0 / 60.0;
	constexpr double PullLift = 140.0;
	constexpr double FallReach = 100.0;
	constexpr double FallLift = 650.0;
	constexpr double SafeAfter = 0.6;
	const FName MassId = TEXT("missa");
	const FName FinalId = TEXT("missa_final");
}

AMindHero& UMindEclipse::Hero() const
{
	return *CastChecked<AMindHero>(GetOwner());
}

void UMindEclipse::Start()
{
	AMindHero& Owner = Hero();
	bActive = true;
	Time = Wait = 0.0;
	Bells = Rings = 0;
	bFloating = bDragging = bFallen = false;
	Struck.Reset();
	Owner.Combat().DrawWeapon(true);
	Owner.SetGhost(true);
	Owner.Anim()->PlayLevitate(false);
	Home = Owner.FindGround();
	OnBeat.Broadcast(EMindEclipseBeat::Started, 0);
}

void UMindEclipse::Advance(double Delta)
{
	const FMindEclipseRules& Rules = MindData::Rules().Eclipse;
	AMindHero& Owner = Hero();
	UMindStage& Stage = UMindStage::Get(*GetWorld());
	Time += Delta;
	const double Stays = 1.0 - MindMath::SmoothStep(Rules.Fall + 0.15, Rules.End, Time);
	Stage.Noir = FMath::Min(Time / NoirIn, 1.0) * NoirMost * Stays;
	Stage.EnemyTime = Time < Rules.Fall ? FMath::Lerp(1.0, SlowTime, FMath::Min(Time / SlowIn, 1.0)) : 1.0;
	Stage.Dusk = FMath::Min(Time / RiseTime, 1.0) * Stays;
	Stage.Cine = MindMath::SmoothStep(0.0, 0.7, Time) * Stays;

	const double Rise = (1.0 - FMath::Cube(1.0 - FMath::Min(Time / RiseTime, 1.0))) * (1.0 - MindMath::SmoothStep(Rules.Fall + 0.1, Rules.End - 0.1, Time));
	Owner.MoveTo(Home + Up * FMath::Max(0.0, Rules.Height * Rise + 8.0 * FMath::Sin(Time * 2.6) * Stays));
	if (!bFloating && Time > FloatFrom)
	{
		bFloating = true;
		Owner.Anim()->PlayLevitate(true);
	}
	while (Bells < BellCount && Time > BellFrom + Bells * BellGap)
	{
		OnBeat.Broadcast(EMindEclipseBeat::Bell, Bells++);
	}
	while (bActive && Rings < Rules.Rings.Num() && Time >= Rules.Rings[Rings].Time)
	{
		Raise(Rings++);
	}
	if (bActive && Time >= Rules.PullFrom && Time < Rules.Fall)
	{
		Drag(Delta);
	}
	if (bActive && !bFallen && Time >= Rules.Fall)
	{
		Fall();
	}
	// o último golpe pode ter encerrado a partida, e ela recolhe o especial
	if (bActive && Time >= Rules.End)
	{
		Finish();
	}
}

void UMindEclipse::Raise(int32 Ring)
{
	const FMindEclipseRules& Rules = MindData::Rules().Eclipse;
	OnBeat.Broadcast(EMindEclipseBeat::Ring, Ring);
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		if (!Struck.Contains(Target) && FVector::Dist2D(Target->GetFeet(), Home) <= Rules.Rings[Ring].Radius + RingReach)
		{
			Struck.Add(Target);
			Hero().Combat().Apply(*Target, { Rules.RingDamage, EMindHitKind::Heavy, RingLift, Target->GetCenter(), Up * 0.5 + (Target->GetFeet() - Home).GetSafeNormal() * 0.4 }, MassId);
		}
	}
}

void UMindEclipse::Drag(double Delta)
{
	const FMindEclipseRules& Rules = MindData::Rules().Eclipse;
	if (!bDragging)
	{
		bDragging = true;
		OnBeat.Broadcast(EMindEclipseBeat::Drag, 0);
	}
	Wait -= Delta;
	const bool bHurts = Wait <= 0.0;
	Wait += bHurts ? PullGap : 0.0;
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		const double Distance = FVector::Dist(Target->GetFeet(), Home);
		if (Distance < Rules.Reach + PullReach)
		{
			Target->Pull(Home, PullSpeed, Delta);
		}
		if (bHurts && Distance < Rules.Reach)
		{
			Hero().Combat().Apply(*Target, { Rules.PullTick, EMindHitKind::Tick, PullLift, Target->GetCenter(), Up }, MassId);
		}
	}
}

void UMindEclipse::Fall()
{
	const FMindEclipseRules& Rules = MindData::Rules().Eclipse;
	bFallen = true;
	OnBeat.Broadcast(EMindEclipseBeat::Fall, 0);
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		if (FVector::Dist(Target->GetFeet(), Home) < Rules.Reach + FallReach)
		{
			Hero().Combat().Apply(*Target, { Rules.FinalDamage, EMindHitKind::Heavy, FallLift, Target->GetCenter(), (Target->GetFeet() - Home).GetSafeNormal() }, FinalId);
		}
	}
}

void UMindEclipse::Finish()
{
	bActive = false;
	UMindStage& Stage = UMindStage::Get(*GetWorld());
	Stage.Noir = Stage.Cine = Stage.Dusk = 0.0;
	Stage.EnemyTime = 1.0;
	AMindHero& Owner = Hero();
	Owner.StandAt(Home);
	Owner.SetGhost(false);
	Owner.Invulnerable = SafeAfter;
	Owner.Anim()->Cancel();
	OnBeat.Broadcast(EMindEclipseBeat::Ended, 0);
}

void UMindEclipse::Abort()
{
	if (bActive)
	{
		Finish();
	}
}
