#include "Combat/MindRequiem.h"

#include "Combat/MindCombat.h"
#include "Combat/MindTarget.h"
#include "Core/MindMath.h"
#include "Core/MindStage.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/World.h"
#include "Player/MindHero.h"
#include "Player/MindHeroAnim.h"
#include "Player/MindHeroMovement.h"

namespace
{
	/** A cor some e volta nestes tempos. */
	constexpr double NoirIn = 0.16;
	constexpr double NoirOut = 0.55;
	constexpr double FreezeTime = 0.12;
	/** Os cortes aceleram. */
	constexpr double CutPower = 1.6;
	/** Meio comprimento de um corte, e quanto ele alcança para os lados. */
	constexpr double CutMin = 450.0;
	constexpr double CutMax = 750.0;
	constexpr double CutWidth = 55.0;
	/** Sem ninguém por perto, os cortes caem em volta daqui. */
	constexpr double StrayReach = 700.0;
	/** A espada começa a deslizar pouco antes do estalo. */
	constexpr double SheatheLead = 0.17;
	constexpr double FinalLift = 500.0;
	constexpr double SafeAfter = 0.6;
	const FName CutId = TEXT("requiem");
	const FName FinalId = TEXT("requiem_final");

	FVector Around(double Reach) { return FVector(FMath::FRandRange(-Reach, Reach), FMath::FRandRange(-Reach, Reach), FMath::FRandRange(-Reach, Reach)); }
}

AMindHero& UMindRequiem::Hero() const
{
	return *CastChecked<AMindHero>(GetOwner());
}

void UMindRequiem::Start()
{
	AMindHero& Owner = Hero();
	bActive = true;
	Time = 0.0;
	Cuts = 0;
	bVanished = bReturned = bSheathing = bClicked = false;
	Owner.Combat().DrawWeapon(true);
	Owner.SetGhost(true);
	Owner.Face(Owner.View.Yaw);
	Owner.Anim()->PlayRequiem(false);
	HomeYaw = Owner.GetActorRotation().Yaw;
	Home = Owner.GetFeet();
	FHitResult Floor;
	if (GetWorld()->LineTraceSingleByObjectType(Floor, Home + FVector(0.0, 0.0, 30.0), Home - FVector(0.0, 0.0, 4000.0), FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		Home = Floor.ImpactPoint;
	}
	OnBeat.Broadcast(EMindRequiemBeat::Started, Owner.GetChest(), Home);
}

void UMindRequiem::Advance(double Delta)
{
	const FMindRequiemRules& Rules = MindData::Rules().Requiem;
	AMindHero& Owner = Hero();
	UMindStage& Stage = UMindStage::Get(*GetWorld());
	Time += Delta;
	Stage.Noir = Time < Rules.Click ? FMath::Min(Time / NoirIn, 1.0) : FMath::Max(0.0, 1.0 - (Time - Rules.Click) / NoirOut);
	Stage.EnemyTime = Time < Rules.Click ? FMath::Max(0.0, 1.0 - Time / FreezeTime) : 1.0;
	Stage.Cine = MindMath::SmoothStep(0.1, 0.8, Time) * (1.0 - MindMath::SmoothStep(Rules.Click, Rules.End, Time));
	if (!bVanished && Time >= Rules.Vanish)
	{
		bVanished = true;
		OnBeat.Broadcast(EMindRequiemBeat::Vanished, Owner.GetChest(), Home);
		Owner.SetBodyShown(false);
	}
	while (Cuts < Rules.Slashes && Time >= Rules.Vanish + (Rules.CutsEnd - Rules.Vanish) * (1.0 - FMath::Pow(1.0 - static_cast<double>(Cuts) / Rules.Slashes, CutPower)))
	{
		Cut();
	}
	if (!bReturned && Time >= Rules.CutsEnd)
	{
		bReturned = true;
		Owner.PlaceAt(Home, HomeYaw);
		Owner.Movement().SetMovementMode(MOVE_Walking);
		Owner.SetBodyShown(true);
		Owner.Anim()->PlayRequiem(true);
		OnBeat.Broadcast(EMindRequiemBeat::Returned, Owner.GetChest(), Home);
	}
	if (!bSheathing && Time >= Rules.Click - SheatheLead)
	{
		bSheathing = true;
		OnBeat.Broadcast(EMindRequiemBeat::Sheathing, Owner.GetChest(), Home);
		Owner.Combat().DrawWeapon(false);
	}
	if (!bClicked && Time >= Rules.Click)
	{
		Click();
	}
	// o último golpe pode ter encerrado a partida, e ela recolhe o especial
	if (bActive && Time >= Rules.End)
	{
		Finish();
	}
}

void UMindRequiem::Cut()
{
	const FMindRequiemRules& Rules = MindData::Rules().Requiem;
	auto Near = UMindTargets::Alive(*GetWorld());
	Near.RemoveAll([&](const UMindTarget* Target) { return FVector::Dist(Target->GetFeet(), Home) >= Rules.Reach; });
	const FVector Middle = Near.IsEmpty()
		? Home + FVector(FMath::FRandRange(-StrayReach, StrayReach), FMath::FRandRange(-StrayReach, StrayReach), FMath::FRandRange(80.0, 200.0))
		: Near[Cuts % Near.Num()]->GetCenter() + Around(30.0);
	++Cuts;
	const double Turn = FMath::FRandRange(0.0, UE_DOUBLE_TWO_PI);
	const FVector Way = FVector(FMath::Cos(Turn), FMath::Sin(Turn), FMath::FRandRange(-0.42, 0.42)).GetSafeNormal();
	const double Half = FMath::FRandRange(CutMin, CutMax);
	FVector From = Middle - Way * Half;
	FVector To = Middle + Way * Half;
	From.Z = FMath::Max(From.Z, Home.Z + 10.0);
	To.Z = FMath::Max(To.Z, Home.Z + 10.0);
	OnBeat.Broadcast(EMindRequiemBeat::Cut, From, To);
	for (UMindTarget* Target : Near)
	{
		if (FMath::PointDistToSegment(Target->GetCenter(), From, To) <= Target->Shape.Radius + CutWidth)
		{
			Hero().Combat().Apply(*Target, { Rules.SlashDamage, EMindHitKind::Tick, 0.0, Target->GetCenter(), Way }, CutId);
		}
	}
}

void UMindRequiem::Click()
{
	const FMindRequiemRules& Rules = MindData::Rules().Requiem;
	bClicked = true;
	UMindStage& Stage = UMindStage::Get(*GetWorld());
	Stage.EnemyTime = 1.0;
	OnBeat.Broadcast(EMindRequiemBeat::Click, Hero().GetChest(), Home);
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		if (FVector::Dist(Target->GetFeet(), Home) <= Rules.Reach)
		{
			Hero().Combat().Apply(*Target, { Rules.FinalDamage, EMindHitKind::Heavy, FinalLift, Target->GetCenter(), (Target->GetFeet() - Home).GetSafeNormal(UE_SMALL_NUMBER, Hero().GetActorForwardVector()) }, FinalId);
		}
	}
}

void UMindRequiem::Finish()
{
	bActive = false;
	UMindStage& Stage = UMindStage::Get(*GetWorld());
	Stage.Noir = Stage.Cine = 0.0;
	Stage.EnemyTime = 1.0;
	AMindHero& Owner = Hero();
	Owner.SetBodyShown(true);
	Owner.SetGhost(false);
	Owner.Invulnerable = SafeAfter;
	Owner.Anim()->Cancel();
	OnBeat.Broadcast(EMindRequiemBeat::Ended, Owner.GetChest(), Home);
}

void UMindRequiem::Abort()
{
	if (bActive)
	{
		Finish();
	}
}
