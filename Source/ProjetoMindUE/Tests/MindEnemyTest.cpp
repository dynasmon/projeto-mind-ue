#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/MindTarget.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Enemies/MindEnemy.h"
#include "Enemies/MindEnemyAnim.h"
#include "Components/SkeletalMeshComponent.h"
#include "Horde/MindSkirmish.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

namespace
{
	UMindSkirmish& SkirmishOf(FMindArena& Arena) { return *Arena.World().GetSubsystem<UMindSkirmish>(); }

	/** Um goblin que acabou de aparecer, andando para o herói. */
	AMindEnemy& AddGoblin(FMindArena& Arena, const FVector& Feet)
	{
		return *SkirmishOf(Arena).Spawn(TEXT("goblin_ladino"), Feet, MindMath::Flat(Arena.Hero->GetFeet() - Feet).GetSafeNormal());
	}

	/** Um goblin de pé, que caça mas não ataca e não morre. */
	AMindEnemy& AddCalmGoblin(FMindArena& Arena, const FVector& Feet)
	{
		AMindEnemy& Goblin = AddGoblin(Arena, Feet);
		Goblin.Wait(99.0);
		Goblin.GetTarget().MaxHp = Goblin.GetTarget().Hp = 9999;
		Arena.RunUntil([&] { return Goblin.GetState() == EMindEnemyState::Hunt; }, 2.0);
		return Goblin;
	}

	void Hit(AMindEnemy& Goblin, int32 Damage, EMindHitKind Kind = EMindHitKind::Normal, double Lift = 0.0)
	{
		Goblin.GetTarget().Strike({ Damage, Kind, Lift, Goblin.GetTarget().GetCenter(), FVector(0.0, -1.0, 0.0) });
	}

	FString Values(const TArray<double>& Of, int32 Digits = 1)
	{
		return FString::JoinBy(Of, TEXT(", "), [&](double Value) { return FString::Printf(TEXT("%.*f"), Digits, Value); });
	}

	double Range(const TArray<double>& Of) { return FMath::Max(Of) - FMath::Min(Of); }
}

/** As seis classes avisam antes de acertar e são diferentes entre si. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyDataTest, "ProjetoMind.Inimigos.Classes", MindGameTestFlags)
bool FMindEnemyDataTest::RunTest(const FString&)
{
	TSet<FString> Kinds;
	for (const FName Id : MindData::Rules().Horde.Classes)
	{
		const UMindEnemyData& Data = MindData::Enemy(Id);
		int32 Strongest = 0;
		for (const FMindEnemyAttack& Attack : Data.Attacks)
		{
			Strongest = FMath::Max(Strongest, Attack.Damage);
			TestTrue(FString::Printf(TEXT("%s: '%s' avisa antes de acertar (%.2f s)"), *Id.ToString(), *Attack.Id.ToString(), Attack.Windup), Attack.Windup >= 0.40f);
		}
		Kinds.Add(FString::Printf(TEXT("%d/%.0f/%d"), Data.MaxHp, Data.Speed, Strongest));
	}
	TestEqual(TEXT("seis classes diferentes em vida, velocidade e dano"), Kinds.Num(), 6);
	const UMindEnemyData& Goblin = MindData::Enemy(TEXT("goblin_ladino"));
	const UMindEnemyData& Orc = MindData::Enemy(TEXT("ork_bruto"));
	TestTrue(TEXT("o ork é lento e duro; o goblin, rápido e frágil"), Orc.Speed < Goblin.Speed && Orc.MaxHp > Goblin.MaxHp * 2);
	return true;
}

/** Aparece, corre até o herói parado, avisa e acerta. Nunca entra no corpo dele. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyHuntTest, "ProjetoMind.Inimigos.Cacar", MindGameTestFlags)
bool FMindEnemyHuntTest::RunTest(const FString&)
{
	TArray<double> Arrivals;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		Arena.Reset(FVector(0.0, 1400.0, 0.0));
		AMindEnemy& Goblin = AddGoblin(Arena, FVector(0.0, -800.0, 0.0));
		Goblin.Wait(8.0);
		const auto Distance = [&] { return FVector::Dist2D(Goblin.GetFeet(), Hero.GetFeet()); };
		double Fastest = 0.0;
		double Time = 0.0;
		for (; Distance() > 420.0 && Time < 8.0; Time += 1.0 / Rate)
		{
			Arena.Step();
			Fastest = FMath::Max(Fastest, Goblin.GetVelocity().Size2D());
		}
		Arrivals.Add(Time);
		Arena.Near(Fastest, 620.0, 1.0, TEXT("velocidade da corrida"));
		Arena.Run(2.0);
		Arena.Near(Distance(), 364.0, 45.0, TEXT("sem a vez, ronda o herói a 3,6 m"));

		// agora ele pode atacar
		int32 Warned = 0;
		int32 Struck = 0;
		double Closest = 1000.0;
		Goblin.OnWarned.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&) { ++Warned; });
		Goblin.OnStruck.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&, bool bLanded) { Struck += bLanded; });
		const double Before = Hero.GetHp();
		Arena.RunUntil([&] { Closest = FMath::Min(Closest, Distance()); return Struck > 0; }, 14.0);
		Arena.Check(Warned > 0 && Struck > 0 && Hero.GetHp() < Before, TEXT("avisa e acerta o herói parado"), FString::Printf(TEXT("%d avisos, %d acertos, vida %.0f"), Warned, Struck, Hero.GetHp()));
		Arena.Check(Closest > 60.0, TEXT("não entra no corpo do herói"), FString::Printf(TEXT("%.0f cm"), Closest));
	}
	AddInfo(FString::Printf(TEXT("tempo até chegar ao herói, valores em segundos a 30, 60, 144 e 240 quadros por segundo: %s"), *Values(Arrivals, 2)));
	TestTrue(TEXT("chega no mesmo tempo em qualquer taxa"), Range(Arrivals) < 0.05);
	return true;
}

/** Cada ataque: quando acerta, quanto avança e quanto tira. Os números são os medidos no original. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyAttackTest, "ProjetoMind.Inimigos.Ataques", MindGameTestFlags)
bool FMindEnemyAttackTest::RunTest(const FString&)
{
	struct FCase
	{
		const TCHAR* Id;
		double From;
		TArray<double> Strikes;
		double Total;
		double Damage;
		double Rise;
	};
	const FCase Cases[] = {
		{ TEXT("estocada"), 160.0, { 0.46 }, 0.96, 7.0, 0.0 },
		{ TEXT("talhos"), 160.0, { 0.48, 1.09 }, 1.43, 10.0, 0.0 },
		{ TEXT("bote"), 480.0, { 0.86 }, 1.46, 10.0, 55.0 },
	};
	for (const double Rate : MindTestRates)
	{
		const double Frame = 1.0 / Rate;
		for (const FCase& Case : Cases)
		{
			FMindArena Arena(*this, Rate);
			Arena.Reset(FVector(0.0, 400.0, 0.0));
			AMindEnemy& Goblin = AddGoblin(Arena, FVector(0.0, 400.0 - Case.From, 0.0));
			const double DamageMult = SkirmishOf(Arena).GetRank().Damage;
			double Time = 0.0;
			TArray<double> Strikes;
			int32 Landed = 0;
			int32 Swings = 0;
			Goblin.OnSwung.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&) { ++Swings; });
			Goblin.OnStruck.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&, bool bLanded) { Strikes.Add(Time); Landed += bLanded; });
			Goblin.ForceAttack(Case.Id);
			double Top = 0.0;
			double Closest = 1000.0;
			while (Goblin.GetAttack() && Time < 3.0)
			{
				Time += Frame;
				Arena.Step();
				Top = FMath::Max(Top, Goblin.GetTarget().Height);
				Closest = FMath::Min(Closest, FVector::Dist2D(Goblin.GetFeet(), Arena.Hero->GetFeet()));
			}
			const FString Name = Case.Id;
			Arena.Check(Strikes.Num() == Case.Strikes.Num() && Landed == Strikes.Num() && Swings == Strikes.Num(), Name + TEXT(": acertos"), FString::Printf(TEXT("%d de %d, %d cortes"), Landed, Strikes.Num(), Swings));
			for (int32 Index = 0; Index < FMath::Min(Strikes.Num(), Case.Strikes.Num()); ++Index)
			{
				Arena.Near(Strikes[Index], Case.Strikes[Index], Frame + 0.012, Name + TEXT(": instante do acerto"));
			}
			Arena.Near(Time, Case.Total, Frame + 0.012, Name + TEXT(": duração"));
			Arena.Near(Arena.Hero->GetMaxHp() - Arena.Hero->GetHp(), Case.Damage * DamageMult, 0.01, Name + TEXT(": dano"));
			Arena.Near(Top, Case.Rise, 1.5, Name + TEXT(": altura do salto"));
			Arena.Check(Closest > 60.0, Name + TEXT(": não entra no corpo do herói"), FString::Printf(TEXT("%.0f cm"), Closest));
			Arena.Check(Goblin.GetTarget().Height == 0.0, Name + TEXT(": termina no chão"));
		}

		// a mira trava antes do golpe: quem sai para o lado na hora certa escapa
		FMindArena Arena(*this, Rate);
		Arena.Reset(FVector(0.0, 400.0, 0.0));
		AMindEnemy& Goblin = AddGoblin(Arena, FVector(0.0, 240.0, 0.0));
		Goblin.ForceAttack(TEXT("estocada"));
		Arena.Run(0.34);
		Arena.Hold(0.0, 1.0);
		Arena.Hero->Movement().StartDash();
		Arena.Run(0.3);
		Arena.Check(Arena.Hero->GetHp() == Arena.Hero->GetMaxHp(), TEXT("a esquiva na hora certa escapa da estocada"));
	}
	return true;
}

/** Empurrões, lançamentos, queda e volta à luta, com as distâncias do original. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyReactionTest, "ProjetoMind.Inimigos.Reacoes", MindGameTestFlags)
bool FMindEnemyReactionTest::RunTest(const FString&)
{
	struct FLaunch
	{
		double Speed;
		double Top;
		double Air;
		double Up;
		double Walked;
	};
	const FLaunch Launches[] = { { 600.0, 97.4, 0.617, 1.967, 68.9 }, { 900.0, 215.3, 0.933, 2.283, 72.8 } };
	for (const double Rate : MindTestRates)
	{
		const double Frame = 1.0 / Rate;
		FMindArena Arena(*this, Rate);
		Arena.Reset(FVector(0.0, 1500.0, 0.0));
		AMindEnemy& Goblin = AddCalmGoblin(Arena, FVector(0.0, 500.0, 0.0));
		const auto Settle = [&] { Goblin.SetActorLocation(FVector(0.0, 500.0, Goblin.GetActorLocation().Z)); };

		// no original, a distância inteira é esta; em 0,4 s já passaram 95% dela
		const TTuple<EMindHitKind, double> Pushes[] = { { EMindHitKind::Normal, 27.3 }, { EMindHitKind::Heavy, 68.6 }, { EMindHitKind::Starter, 56.1 } };
		for (const auto& [Kind, Distance] : Pushes)
		{
			Settle();
			const FVector From = Goblin.GetFeet();
			Hit(Goblin, 5, Kind);
			Arena.Check(Goblin.GetState() == EMindEnemyState::Stagger, TEXT("o golpe faz o goblin cambalear"));
			Arena.Run(0.4);
			Arena.Near(From.Y - Goblin.GetFeet().Y, Distance * 0.955, 1.5, TEXT("distância do empurrão"));
			Arena.Run(0.4);
		}

		for (const FLaunch& Launch : Launches)
		{
			Settle();
			const FVector From = Goblin.GetFeet();
			Hit(Goblin, 5, EMindHitKind::Heavy, Launch.Speed);
			Arena.Check(Goblin.GetState() == EMindEnemyState::Air, TEXT("o golpe ascendente lança o goblin"));
			double Top = 0.0;
			double Air = 0.0;
			double Time = 0.0;
			while (Goblin.GetState() != EMindEnemyState::Hunt && Time < 4.0)
			{
				Time += Frame;
				Arena.Step();
				Top = FMath::Max(Top, Goblin.GetTarget().Height);
				Air += Goblin.GetState() == EMindEnemyState::Air ? Frame : 0.0;
			}
			Arena.Near(Top, Launch.Top, 2.0, TEXT("altura do lançamento"));
			Arena.Near(Air, Launch.Air, Frame + 0.01, TEXT("tempo no ar"));
			Arena.Near(Time, Launch.Up, 3.0 * Frame + 0.01, TEXT("tempo até voltar a caçar"));
			Arena.Near(From.Y - Goblin.GetFeet().Y, Launch.Walked, 3.0, TEXT("distância percorrida no lançamento"));
			Arena.Check(Goblin.GetTarget().Height == 0.0 && FMath::Abs(Goblin.GetFeet().Z) < 1.0, TEXT("cai no chão"));
		}

		// salto interrompido no alto: o corpo cai, não fica suspenso
		Settle();
		Goblin.ForceAttack(TEXT("bote"));
		const bool bUp = Arena.RunUntil([&] { return Goblin.GetTarget().Height > 25.0; }, 1.5);
		Hit(Goblin, 60, EMindHitKind::Heavy);
		Arena.Run(0.6);
		Arena.Check(bUp && Goblin.GetTarget().Height == 0.0, TEXT("salto interrompido termina no chão"));
	}
	return true;
}

/** Morre, sai da conta, some em sombra e volta inteiro numa próxima luta. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyDeathTest, "ProjetoMind.Inimigos.Morte", MindGameTestFlags)
bool FMindEnemyDeathTest::RunTest(const FString&)
{
	for (const double Rate : { 30.0, 144.0 })
	{
		FMindArena Arena(*this, Rate);
		UMindSkirmish& Skirmish = SkirmishOf(Arena);
		Arena.Reset(FVector(0.0, 1000.0, 0.0));
		AMindEnemy& Goblin = AddGoblin(Arena, FVector(0.0, 500.0, 0.0));
		Goblin.Wait(99.0);
		Arena.Run(1.3);
		Arena.Check(Goblin.GetTarget().bAlive && Skirmish.Living.Num() == 1, TEXT("entra na conta dos vivos"));
		Hit(Goblin, 9999, EMindHitKind::Heavy);
		Arena.Check(!Goblin.GetTarget().bAlive && Skirmish.Living.IsEmpty(), TEXT("morre e sai da conta"));
		Arena.Run(1.9);
		Arena.Check(!Goblin.IsHidden(), TEXT("o corpo ainda está virando sombra"));
		Arena.Run(0.4);
		Arena.Check(Goblin.IsHidden() && Goblin.GetState() == EMindEnemyState::Off, TEXT("o corpo some"));

		// o mesmo corpo volta, inteiro, e segura o herói
		AMindEnemy& Again = AddGoblin(Arena, FVector(0.0, 700.0, 0.0));
		Again.Wait(99.0);
		Arena.Check(&Again == &Goblin && Again.GetTarget().bAlive && !Again.IsHidden(), TEXT("o corpo é reaproveitado"));
		Arena.Run(1.0);
		Arena.Check(FMath::Abs(Again.GetFeet().Z) < 1.0, TEXT("reaproveitado, não atravessa o chão"), FString::SanitizeFloat(Again.GetFeet().Z));

		// dispensado e chamado no mesmo quadro
		Skirmish.Dismiss();
		AMindEnemy& Quick = AddGoblin(Arena, FVector(0.0, 300.0, 0.0));
		Quick.Wait(99.0);
		Arena.Run(0.8);
		Arena.Check(FMath::Abs(Quick.GetFeet().Z) < 1.0 && Quick.GetTarget().bAlive, TEXT("chamado no mesmo quadro, continua com colisão"));

		// quem caiu do mapa sem lugar para voltar sai da luta em vez de cair para sempre
		Quick.SetActorLocation(FVector(0.0, 0.0, -900.0));
		Arena.Run(0.2);
		Arena.Check(Skirmish.Living.IsEmpty(), TEXT("quem saiu do mapa não fica preso na conta"));
	}
	return true;
}

/** A vez de atacar: ninguém é massacrado de uma vez e ninguém prende a fila. O herói caído é comemorado. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyTurnTest, "ProjetoMind.Inimigos.Vez", MindGameTestFlags)
bool FMindEnemyTurnTest::RunTest(const FString&)
{
	for (const double Rate : { 30.0, 144.0 })
	{
		FMindArena Arena(*this, Rate);
		UMindSkirmish& Skirmish = SkirmishOf(Arena);
		Arena.Reset(FVector(0.0, 400.0, 0.0));
		for (int32 Index = 0; Index < 5; ++Index)
		{
			AddGoblin(Arena, FVector(-300.0 + Index * 150.0, -200.0, 0.0));
		}
		int32 Most = 0;
		int32 Struck = 0;
		int32 Cheers = 0;
		// um salto pode cair sobre outro goblin, mas os dois se separam logo
		double Piled = 0.0;
		double LongestPile = 0.0;
		for (AMindEnemy* Goblin : Skirmish.Living)
		{
			Goblin->OnStruck.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&, bool) { ++Struck; });
			Goblin->OnCheered.AddLambda([&](AMindEnemy&) { ++Cheers; });
		}
		Arena.Run(1.2);
		for (int32 Left = FMath::RoundToInt32(8.0 * Rate); Left > 0; --Left)
		{
			Arena.Step();
			Arena.Hero->Revive();
			int32 Attacking = 0;
			bool bPiled = false;
			for (const AMindEnemy* Goblin : Skirmish.Living)
			{
				Attacking += Goblin->GetState() == EMindEnemyState::Attack;
				for (const AMindEnemy* Other : Skirmish.Living)
				{
					bPiled |= Goblin != Other && FVector::Dist2D(Goblin->GetFeet(), Other->GetFeet()) < 40.0;
				}
			}
			Most = FMath::Max(Most, Attacking);
			Piled = bPiled ? Piled + 1.0 / Rate : 0.0;
			LongestPile = FMath::Max(LongestPile, Piled);
		}
		Arena.Check(Most == Skirmish.GetRank().Queue.Melee, TEXT("só atacam juntos quantos a dificuldade deixa"), FString::FromInt(Most));
		Arena.Check(Struck >= 3, TEXT("a fila anda: vários ataques em 8 s"), FString::FromInt(Struck));
		Arena.Check(LongestPile < 0.6, TEXT("os corpos não se amontoam"), FString::Printf(TEXT("%.2f s"), LongestPile));

		Arena.Hero->TakeHit(9999.0, EMindHitKind::Heavy, FVector::ZeroVector, 0.0);
		Arena.Run(4.0);
		Arena.Check(!Arena.Hero->IsAlive() && Cheers >= 5, TEXT("comemoram a queda do herói"), FString::FromInt(Cheers));
	}
	return true;
}

#endif
