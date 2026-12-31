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
#include "Components/StaticMeshComponent.h"
#include "Horde/MindHorde.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

namespace
{
	UMindHorde& HordeOf(FMindArena& Arena) { return UMindHorde::Get(Arena.World()); }

	/** Um inimigo que acabou de aparecer, andando para o herói. */
	AMindEnemy& AddEnemy(FMindArena& Arena, FName Class, const FVector& Feet)
	{
		return HordeOf(Arena).Spawn(Class, Feet, MindMath::Flat(Arena.Hero->GetFeet() - Feet).GetSafeNormal());
	}

	AMindEnemy& AddGoblin(FMindArena& Arena, const FVector& Feet)
	{
		return AddEnemy(Arena, TEXT("goblin_ladino"), Feet);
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

/** A capa do Senhor da Guerra pende das costas: não deita no ar, não vira por cima do ombro e as tiras não se separam. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyCapeTest, "ProjetoMind.Inimigos.Capa", MindGameTestFlags)
bool FMindEnemyCapeTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate, false);
		Arena.Reset(FVector(0.0, 1400.0, 0.0), -90.0);
		AMindEnemy& Chief = AddEnemy(Arena, TEXT("ork_chefe"), FVector::ZeroVector);
		Chief.Wait(99.0);
		Chief.GetTarget().MaxHp = Chief.GetTarget().Hp = 99999;

		// das tiras: a inclinação média, o quanto a barra sobe acima do ombro e passa à frente dele, e o quanto o pano estica
		double Lean, Rise, Ahead, Stretch;
		int32 Looks;
		const auto Clear = [&] { Lean = Stretch = 0.0; Rise = Ahead = -1000.0; Looks = 0; };
		const auto Bone = [&](int32 Strip, int32 Link) { return Chief.GetMesh()->GetBoneLocation(*FString::Printf(TEXT("capa_%d_%d"), Strip, Link)); };
		const auto Step = [&]
		{
			Arena.Step();
			for (int32 Strip = 0; Strip < 3; ++Strip)
			{
				const FVector Hang = Bone(Strip, 3) - Bone(Strip, 0);
				Lean += (FMath::RadiansToDegrees(FMath::Acos(-Hang.GetSafeNormal().Z)) - Lean) / ++Looks;
				Rise = FMath::Max(Rise, Hang.Z);
				Ahead = FMath::Max(Ahead, Hang | Chief.GetActorForwardVector());
				for (int32 Link = 1; Link < 4 && Strip > 0; ++Link)
				{
					Stretch = FMath::Max(Stretch, FVector::Dist(Bone(Strip, Link), Bone(Strip - 1, Link)) / FVector::Dist(Bone(Strip, 0), Bone(Strip - 1, 0)));
				}
			}
		};
		const auto Judge = [&](const TCHAR* What, double MaxLean, double MaxRise, double MaxAhead, double MaxStretch)
		{
			const FString Name = FString::Printf(TEXT("capa, %s, %.0f FPS"), What, Rate);
			TestTrue(FString::Printf(TEXT("%s: pende, inclinação média de %.0f°"), *Name, Lean), Lean < MaxLean);
			TestTrue(FString::Printf(TEXT("%s: a barra fica abaixo do ombro, %.0f cm"), *Name, Rise), Rise < MaxRise);
			TestTrue(FString::Printf(TEXT("%s: fica atrás do corpo, %.0f cm"), *Name, Ahead), Ahead < MaxAhead);
			// modelada, a barra já é 1,41 vez mais larga que os ombros
			TestTrue(FString::Printf(TEXT("%s: as tiras não se separam, %.2f"), *Name, Stretch), Stretch < MaxStretch);
			if (Rate == 60.0 || MaxRise < 100.0)
			{
				AddInfo(FString::Printf(TEXT("%s: valores inclina %.0f°, sobe %.0f, à frente %.0f, estica %.2f"), *Name, Lean, Rise, Ahead, Stretch));
			}
		};

		// corre atrás do herói, com uma curva fechada no meio
		Arena.Run(1.0);
		Clear();
		for (int32 Frame = 0; Frame < Rate * 4.0; ++Frame)
		{
			if (Frame == FMath::RoundToInt32(Rate * 1.8))
			{
				Arena.Reset(FVector(1500.0, 0.0, 0.0), 180.0);
			}
			Step();
		}
		Judge(TEXT("correndo"), 65.0, 20.0, 0.0, 1.75);

		// passo lento, depois de assentar
		Arena.Reset(Chief.GetFeet() + Chief.GetActorForwardVector() * 150.0, 0.0);
		Arena.Run(2.0);
		Clear();
		for (int32 Frame = 0; Frame < Rate; ++Frame)
		{
			Step();
		}
		Judge(TEXT("andando"), 65.0, 20.0, 0.0, 1.75);

		for (const TCHAR* Attack : { TEXT("terremoto"), TEXT("varrer"), TEXT("fender"), TEXT("salto"), TEXT("rugido") })
		{
			Arena.Reset(Chief.GetFeet() + Chief.GetActorForwardVector() * 420.0, 0.0);
			Arena.Hero->Revive();
			Clear();
			Chief.ForceAttack(Attack);
			while (Chief.GetAttack())
			{
				Step();
			}
			// curvado até o chão ou caindo do salto, ela voa, até ficar esticada para cima (121 cm); o que não pode é enrolar por cima da cabeça
			Judge(Attack, 100.0, 125.0, 110.0, 2.4);
		}
	}
	return true;
}

/** O salto joga a capa para cima. Ela tem de voltar às costas logo depois: nem dobrada, nem com as tiras trocadas de lado. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyCapeLeapTest, "ProjetoMind.Inimigos.CapaSalto", MindGameTestFlags)
bool FMindEnemyCapeLeapTest::RunTest(const FString&)
{
	for (const double Rate : { 30.0, 60.0, 144.0 })
	{
		FMindArena Arena(*this, Rate, false);
		AMindEnemy& Chief = AddEnemy(Arena, TEXT("ork_chefe"), FVector::ZeroVector);
		Chief.Wait(999.0);
		Chief.GetTarget().MaxHp = Chief.GetTarget().Hp = 99999;
		const auto Bone = [&](int32 Strip, int32 Link) { return Chief.GetMesh()->GetBoneLocation(*FString::Printf(TEXT("capa_%d_%d"), Strip, Link)); };
		// dobrada: um elo aponta para o lado contrário do de cima; trocada: a tira da direita passou para a esquerda da vizinha
		const auto Folded = [&]
		{
			for (int32 Strip = 0; Strip < 3; ++Strip)
			{
				for (int32 Link = 1; Link < 3; ++Link)
				{
					if (((Bone(Strip, Link + 1) - Bone(Strip, Link)).GetSafeNormal() | (Bone(Strip, Link) - Bone(Strip, Link - 1)).GetSafeNormal()) < -0.2)
					{
						return true;
					}
				}
			}
			return false;
		};
		const auto Crossed = [&]
		{
			for (int32 Strip = 1; Strip < 3; ++Strip)
			{
				for (int32 Link = 1; Link < 4; ++Link)
				{
					if (((Bone(Strip, Link) - Bone(Strip - 1, Link)) | (Bone(Strip, 0) - Bone(Strip - 1, 0))) < 0.0)
					{
						return true;
					}
				}
			}
			return false;
		};
		// por quanto tempo seguido ela fica assim: um corpo que gira depressa ainda a torce por um instante
		double Fold = 0.0, LongestFold = 0.0, Cross = 0.0, LongestCross = 0.0;
		constexpr int32 Leaps = 40;
		for (int32 Turn = 0; Turn < Leaps; ++Turn)
		{
			Arena.Reset(Chief.GetFeet() + Chief.GetActorForwardVector() * (300.0 + 10.0 * Turn), 0.0);
			Arena.Hero->Revive();
			Chief.ForceAttack(TEXT("salto"));
			Arena.RunUntil([&] { return !Chief.GetAttack(); }, 6.0);
			for (int32 Frame = 1; Frame <= Rate * 2.0; ++Frame)
			{
				Arena.Step();
				Fold = Folded() ? Fold + 1.0 / Rate : 0.0;
				Cross = Crossed() ? Cross + 1.0 / Rate : 0.0;
				LongestFold = FMath::Max(LongestFold, Fold);
				LongestCross = FMath::Max(LongestCross, Cross);
			}
		}
		AddInfo(FString::Printf(TEXT("valores da capa depois de %d saltos a %.0f FPS: ficou no máximo %.2f s dobrada e %.2f s torcida"), Leaps, Rate, LongestFold, LongestCross));
		TestTrue(FString::Printf(TEXT("a %.0f FPS a capa volta às costas sozinha"), Rate), FMath::Max(LongestFold, LongestCross) < 0.5);
	}
	return true;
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

/** Quem surge da sombra ou apanha brilha por um instante. Se o corpo entrasse no retrato que o Lumen guarda, continuaria aceso por segundos. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyGlowTest, "ProjetoMind.Inimigos.LuzPresa", MindGameTestFlags)
bool FMindEnemyGlowTest::RunTest(const FString&)
{
	FMindArena Arena(*this, 60.0, false);
	TArray<const AActor*> Everyone = { Arena.Hero };
	for (const FName Id : MindData::Rules().Horde.Classes)
	{
		Everyone.Add(&AddEnemy(Arena, Id, FVector(0.0, -600.0, 0.0)));
	}
	for (const AActor* Someone : Everyone)
	{
		int32 Parts = 0;
		Someone->ForEachComponent<UMeshComponent>(false, [&](const UMeshComponent* Part)
		{
			if (Part->IsA<USkeletalMeshComponent>() || Part->IsA<UStaticMeshComponent>())
			{
				++Parts;
				TestFalse(FString::Printf(TEXT("%s: '%s' fica fora do retrato do Lumen"), *Someone->GetName(), *Part->GetName()), Part->bAffectDynamicIndirectLighting != 0);
			}
		});
		TestTrue(TEXT("tem corpo"), Parts > 0);
	}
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
		Goblin.OnStruck.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&, const FVector&, bool bLanded) { Struck += bLanded; });
		const double Before = Hero.GetHp();
		Arena.RunUntil([&] { Closest = FMath::Min(Closest, Distance()); return Struck > 0; }, 14.0);
		Arena.Check(Warned > 0 && Struck > 0 && Hero.GetHp() < Before, TEXT("avisa e acerta o herói parado"), FString::Printf(TEXT("%d avisos, %d acertos, vida %.0f"), Warned, Struck, Hero.GetHp()));
		Arena.Check(Closest > 60.0, TEXT("não entra no corpo do herói"), FString::Printf(TEXT("%.0f cm"), Closest));
	}
	AddInfo(FString::Printf(TEXT("tempo até chegar ao herói, valores em segundos a 30, 60, 144 e 240 quadros por segundo: %s"), *Values(Arrivals, 2)));
	TestTrue(TEXT("chega no mesmo tempo em qualquer taxa"), Range(Arrivals) < 0.05);
	return true;
}

/** Cada ataque de cada classe: quando acerta, quanto avança e quanto tira. Os números são os medidos no original. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyAttackTest, "ProjetoMind.Inimigos.Ataques", MindGameTestFlags)
bool FMindEnemyAttackTest::RunTest(const FString&)
{
	struct FCase
	{
		const TCHAR* Class;
		const TCHAR* Id;
		double From;
		TArray<double> Strikes;
		double Total;
		double Damage;
		double Rise;
		/** Centímetros andados até o golpe; menor que zero, não conferidos: os saltos daqui caem no ponto avisado, os de lá passavam. */
		double Walked;
		/** Quantos golpes entram: depois do primeiro o herói fica protegido por um instante. */
		int32 Landed;
	};
	const FCase Cases[] = {
		{ TEXT("goblin_ladino"), TEXT("estocada"), 160.0, { 0.46 }, 0.96, 7.0, 0.0, -1.0, 1 },
		{ TEXT("goblin_ladino"), TEXT("talhos"), 160.0, { 0.48, 1.09 }, 1.43, 10.0, 0.0, -1.0, 2 },
		{ TEXT("goblin_ladino"), TEXT("bote"), 480.0, { 0.86 }, 1.46, 10.0, 55.0, -1.0, 1 },
		{ TEXT("goblin_lanceiro"), TEXT("lancada"), 260.0, { 0.62 }, 1.24, 11.0, 0.0, 124.5, 1 },
		{ TEXT("goblin_lanceiro"), TEXT("varrida"), 210.0, { 0.66 }, 1.31, 9.0, 0.0, 69.3, 1 },
		{ TEXT("goblin_xama"), TEXT("orbe"), 600.0, { 0.85 }, 1.40, 11.0, 0.0, 0.0, 0 },
		{ TEXT("goblin_xama"), TEXT("praga"), 600.0, { 0.80 }, 1.50, 15.0, 0.0, 0.0, 0 },
		{ TEXT("ork_berserker"), TEXT("cruz"), 250.0, { 0.58 }, 1.18, 15.0, 0.0, 94.0, 1 },
		{ TEXT("ork_berserker"), TEXT("furia"), 230.0, { 0.46, 0.744, 1.251 }, 1.58, 20.0, 0.0, 82.3, 2 },
		{ TEXT("ork_berserker"), TEXT("salto"), 750.0, { 1.02 }, 1.82, 20.0, 82.7, -1.0, 1 },
		{ TEXT("ork_bruto"), TEXT("esmagar"), 310.0, { 1.05 }, 2.05, 26.0, 0.0, 61.8, 1 },
		{ TEXT("ork_bruto"), TEXT("varrer"), 280.0, { 0.82 }, 1.57, 17.0, 0.0, 61.1, 1 },
		{ TEXT("ork_bruto"), TEXT("fender"), 310.0, { 0.92 }, 1.82, 22.0, 0.0, 68.8, 1 },
		{ TEXT("ork_chefe"), TEXT("terremoto"), 450.0, { 1.20 }, 2.25, 30.0, 0.0, 102.4, 1 },
		{ TEXT("ork_chefe"), TEXT("varrer"), 400.0, { 0.92 }, 1.67, 22.0, 0.0, 83.9, 1 },
		{ TEXT("ork_chefe"), TEXT("fender"), 420.0, { 1.00 }, 1.90, 26.0, 0.0, 68.6, 1 },
		{ TEXT("ork_chefe"), TEXT("salto"), 1000.0, { 1.28 }, 2.23, 28.0, 112.8, -1.0, 1 },
		{ TEXT("ork_chefe"), TEXT("rugido"), 600.0, { 1.10 }, 2.00, 0.0, 0.0, 0.0, 0 },
	};
	for (const double Rate : MindTestRates)
	{
		const double Frame = 1.0 / Rate;
		for (const FCase& Case : Cases)
		{
			FMindArena Arena(*this, Rate);
			Arena.Reset(FVector(0.0, 400.0, 0.0));
			AMindEnemy& Goblin = AddEnemy(Arena, Case.Class, FVector(0.0, 400.0 - Case.From, 0.0));
			Goblin.Wait(99.0);
			const FVector From = Goblin.GetFeet();
			const double DamageMult = HordeOf(Arena).GetRank().Damage;
			double Walked = 0.0;
			FVector Landing = FVector::ZeroVector;
			double Time = 0.0;
			TArray<double> Strikes;
			int32 Landed = 0;
			int32 Swings = 0;
			Goblin.OnSwung.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&) { ++Swings; });
			Goblin.OnStruck.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&, const FVector& At, bool bLanded)
			{
				Landing = At;
				Walked = Strikes.IsEmpty() ? FVector::Dist2D(From, Goblin.GetFeet()) : Walked;
				Strikes.Add(Time);
				Landed += bLanded;
			});
			Goblin.ForceAttack(Case.Id);
			const FMindEnemyAttack& Attack = *Goblin.GetAttack();
			const bool bSwings = Attack.Projectile == EMindProjectile::None && Attack.Summon == 0;
			double Top = 0.0;
			double Closest = 1000.0;
			while (Goblin.GetAttack() && Time < 3.0)
			{
				Time += Frame;
				Arena.Step();
				if (Strikes.Num() == 1 && Strikes[0] == Time)
				{
					// a curva da queda muda o jeito, não a hora: no quadro do dano a arma está no ponto do impacto
					const double Clip = CastChecked<UMindEnemyAnim>(Goblin.GetMesh()->GetAnimInstance())->GetClipTime();
					const double Slack = 1.6 * Frame * (Attack.ClipTo - Attack.ClipHit) / Attack.Recover + 0.002;
					Arena.Check(Clip >= Attack.ClipHit - 0.002 && Clip <= Attack.ClipHit + Slack, FString::Printf(TEXT("%s, %s: a arma no ponto do impacto"), Case.Class, Case.Id), FString::Printf(TEXT("%.3f, esperado %.3f"), Clip, Attack.ClipHit));
				}
				Top = FMath::Max(Top, Goblin.GetTarget().Height);
				Closest = FMath::Min(Closest, FVector::Dist2D(Goblin.GetFeet(), Arena.Hero->GetFeet()));
			}
			const FString Name = FString::Printf(TEXT("%s, %s"), Case.Class, Case.Id);
			Arena.Check(Strikes.Num() == Case.Strikes.Num() && Landed == Case.Landed && Swings == (bSwings ? Strikes.Num() : 0), Name + TEXT(": acertos"), FString::Printf(TEXT("%d de %d, %d cortes"), Landed, Strikes.Num(), Swings));
			for (int32 Index = 0; Index < FMath::Min(Strikes.Num(), Case.Strikes.Num()); ++Index)
			{
				Arena.Near(Strikes[Index], Case.Strikes[Index], Frame + 0.012, Name + TEXT(": instante do acerto"));
			}
			Arena.Near(Time, Case.Total, Frame + 0.012, Name + TEXT(": duração"));
			if (Case.Walked >= 0.0)
			{
				// quanto maior o quadro, mais grosso o passo
				Arena.Near(Walked, Case.Walked, 5.0 + 200.0 * Frame, Name + TEXT(": quanto avançou"));
			}
			if (Attack.Area > 0.0f && bSwings)
			{
				const double Reach = Attack.AreaAt + FMath::Clamp(Case.From - Attack.AreaAt, 0.0, static_cast<double>(Attack.Lunge));
				Arena.Near(FVector::Dist2D(From, Landing), Reach, 1.5, Name + TEXT(": onde cai"));
			}
			Arena.Check(Goblin.GetTarget().Height == 0.0, Name + TEXT(": termina no chão"));
			// o orbe e a praga ainda têm de chegar, sem que ele comece outro ataque
			Goblin.Wait(99.0);
			Arena.Run(0.8);
			Arena.Near(Arena.Hero->GetMaxHp() - Arena.Hero->GetHp(), Case.Damage * DamageMult, 0.01, Name + TEXT(": dano"));
			Arena.Near(Top, Case.Rise, 1.5, Name + TEXT(": altura do salto"));
			Arena.Check(Closest > 60.0, Name + TEXT(": não entra no corpo do herói"), FString::Printf(TEXT("%.0f cm"), Closest));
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

/**
 * A pancada no chão cai onde o círculo de perigo mostrou: depois que a mira trava, ele não escorrega mais, nem se o herói
 * corre, nem se o inimigo apanha no meio. No original o ponto andava até o último instante.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyWarningTest, "ProjetoMind.Inimigos.Aviso", MindGameTestFlags)
bool FMindEnemyWarningTest::RunTest(const FString&)
{
	const TTuple<const TCHAR*, const TCHAR*, double> Cases[] = {
		{ TEXT("ork_bruto"), TEXT("esmagar"), 310.0 }, { TEXT("ork_berserker"), TEXT("salto"), 700.0 }, { TEXT("ork_chefe"), TEXT("terremoto"), 450.0 }, { TEXT("ork_chefe"), TEXT("salto"), 1000.0 } };
	for (const double Rate : MindTestRates)
	{
		for (const auto& [Class, Id, Distance] : Cases)
		{
			for (const bool bHitMidway : { false, true })
			{
				FMindArena Arena(*this, Rate);
				Arena.Reset(FVector(0.0, 400.0, 0.0));
				AMindEnemy& Enemy = AddEnemy(Arena, Class, FVector(0.0, 400.0 - Distance, 0.0));
				Enemy.Wait(99.0);
				Enemy.GetTarget().MaxHp = Enemy.GetTarget().Hp = 9999;
				Enemy.ForceAttack(Id);
				const FMindEnemyAttack& Attack = *Enemy.GetAttack();
				Arena.Hero->Movement().bWishRun = true;
				Arena.Hold(0.0, 1.0);
				TOptional<FVector> Locked;
				double Slip = 0.0;
				double Miss = -1.0;
				double Stood = 0.0;
				double Filled = 0.0;
				bool bHit = !bHitMidway;
				Enemy.OnStruck.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&, const FVector& At, bool)
				{
					Miss = Locked ? FVector::Dist2D(At, *Locked) : 1000.0;
					Stood = FVector::Dist2D(Enemy.GetFeet(), At);
				});
				const double Lock = Attack.LungeFrom > 0.0f ? 0.60 : 0.72;
				while (Miss < 0.0 && Enemy.GetAttack())
				{
					Arena.Step();
					if (const TOptional<FMindWarning> Warning = Enemy.GetWarning())
					{
						Filled = Warning->Share;
						if (!Locked && Warning->Share > Lock + 1.01 / Rate / Attack.Windup)
						{
							Locked = Warning->At;
						}
						Slip = Locked ? FMath::Max(Slip, FVector::Dist2D(*Locked, Warning->At)) : Slip;
						if (!bHit && Warning->Share > 0.8)
						{
							bHit = true;
							Hit(Enemy, 20, EMindHitKind::Heavy);
						}
					}
				}
				const FString Name = FString::Printf(TEXT("%s, %s%s"), Class, Id, bHitMidway ? TEXT(", apanhando no meio") : TEXT(""));
				Arena.Check(Locked && Slip < 0.5, Name + TEXT(": o círculo não escorrega"), FString::Printf(TEXT("%.1f cm"), Slip));
				Arena.Check(Miss >= 0.0 && Miss < 0.5, Name + TEXT(": a pancada cai no círculo"), FString::Printf(TEXT("a %.1f cm"), Miss));
				Arena.Near(Stood, Attack.AreaAt, 45.0, Name + TEXT(": a arma alcança o lugar da pancada"));
				Arena.Check(Filled > 0.9, Name + TEXT(": o círculo enche até a hora do golpe"), FString::SanitizeFloat(Filled));
			}
		}
	}
	return true;
}

/** Ferido, o ork entra em fúria: corre mais, bate mais forte e avisa menos, mas o golpe já anunciado não encurta. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEnemyFuryTest, "ProjetoMind.Inimigos.Furia", MindGameTestFlags)
bool FMindEnemyFuryTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		const double Frame = 1.0 / Rate;
		FMindArena Arena(*this, Rate);
		Arena.Reset(FVector(0.0, 4000.0, 0.0));
		AMindEnemy& Orc = AddEnemy(Arena, TEXT("ork_berserker"), FVector::ZeroVector);
		int32 Enraged = 0;
		int32 Steps = 0;
		TArray<double> Strikes;
		double Time = 0.0;
		Orc.OnEnraged.AddLambda([&](AMindEnemy&) { ++Enraged; });
		Orc.OnStep.AddLambda([&](AMindEnemy&) { ++Steps; });
		Orc.OnStruck.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&, const FVector&, bool) { Strikes.Add(Time); });
		Orc.Wait(99.0);
		Arena.Run(2.6);
		const double Calm = Orc.GetVelocity().Size2D();
		Arena.Near(Calm, 560.0, 3.0, TEXT("velocidade do berserker"));
		Arena.Check(Steps >= 5, TEXT("os passos do ork são ouvidos"), FString::FromInt(Steps));

		// quase no limite, um tiro o enfurece no meio do golpe
		const auto Swing = [&](double Shot)
		{
			Arena.Reset(Orc.GetFeet() + FVector(0.0, 240.0, 0.0));
			Strikes.Reset();
			Orc.ForceAttack(TEXT("cruz"));
			for (Time = Frame; Orc.GetAttack() && Time < 3.0; Time += Frame)
			{
				if (Shot > 0.0 && Time >= Shot)
				{
					Shot = 0.0;
					Hit(Orc, 10, EMindHitKind::Gun);
				}
				Arena.Step();
			}
			return Arena.Hero->GetMaxHp() - Arena.Hero->GetHp();
		};
		Orc.GetTarget().Hp = 112;
		const double Hurt = Swing(0.2);
		Arena.Check(Orc.IsAngry() && Enraged == 1, TEXT("ferido, entra em fúria uma vez"), FString::FromInt(Enraged));
		Arena.Check(Strikes.Num() == 1, TEXT("o golpe em curso continua"), FString::FromInt(Strikes.Num()));
		Arena.Near(Strikes.IsEmpty() ? 0.0 : Strikes[0], 0.58, Frame + 0.012, TEXT("a fúria não encurta o golpe já anunciado"));
		Arena.Near(Hurt, 15.0 * 1.15, 0.01, TEXT("dano em fúria"));
		Swing(0.0);
		Arena.Near(Strikes.IsEmpty() ? 0.0 : Strikes[0], 0.58 / 1.18, Frame + 0.012, TEXT("em fúria, o próximo golpe avisa menos"));

		Arena.Reset(Orc.GetFeet() + FVector(0.0, 5000.0, 0.0));
		Orc.Wait(99.0);
		Arena.Run(2.0);
		Arena.Near(Orc.GetVelocity().Size2D(), Calm * 1.25, 3.0, TEXT("velocidade em fúria"));

		// o chefe é pesado demais para voar
		AMindEnemy& Chief = AddEnemy(Arena, TEXT("ork_chefe"), Orc.GetFeet() + FVector(500.0, 0.0, 0.0));
		Chief.Wait(99.0);
		Arena.Run(1.6);
		Hit(Chief, 5, EMindHitKind::Heavy, 600.0);
		Hit(Orc, 5, EMindHitKind::Heavy, 600.0);
		Arena.Check(Chief.GetState() != EMindEnemyState::Air && Orc.GetState() == EMindEnemyState::Air, TEXT("o golpe ascendente lança o berserker, mas não o chefe"));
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
		UMindHorde& Horde = HordeOf(Arena);
		Arena.Reset(FVector(0.0, 1000.0, 0.0));
		AMindEnemy& Goblin = AddGoblin(Arena, FVector(0.0, 500.0, 0.0));
		Goblin.Wait(99.0);
		Arena.Run(1.3);
		Arena.Check(Goblin.GetTarget().bAlive && Horde.Living.Num() == 1, TEXT("entra na conta dos vivos"));
		Hit(Goblin, 9999, EMindHitKind::Heavy);
		Arena.Check(!Goblin.GetTarget().bAlive && Horde.Living.IsEmpty(), TEXT("morre e sai da conta"));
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
		Horde.Stop();
		AMindEnemy& Quick = AddGoblin(Arena, FVector(0.0, 300.0, 0.0));
		Quick.Wait(99.0);
		Arena.Run(0.8);
		Arena.Check(FMath::Abs(Quick.GetFeet().Z) < 1.0 && Quick.GetTarget().bAlive, TEXT("chamado no mesmo quadro, continua com colisão"));

		// quem caiu do mapa sem lugar para voltar sai da luta em vez de cair para sempre
		Quick.SetActorLocation(FVector(0.0, 0.0, -900.0));
		Arena.Run(0.2);
		Arena.Check(Horde.Living.IsEmpty(), TEXT("quem saiu do mapa não fica preso na conta"));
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
		UMindHorde& Horde = HordeOf(Arena);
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
		for (AMindEnemy* Goblin : Horde.Living)
		{
			Goblin->OnStruck.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&, const FVector&, bool) { ++Struck; });
			Goblin->OnCheered.AddLambda([&](AMindEnemy&) { ++Cheers; });
		}
		Arena.Run(1.2);
		for (int32 Left = FMath::RoundToInt32(8.0 * Rate); Left > 0; --Left)
		{
			Arena.Step();
			Arena.Hero->Revive();
			int32 Attacking = 0;
			bool bPiled = false;
			for (const AMindEnemy* Goblin : Horde.Living)
			{
				Attacking += Goblin->GetState() == EMindEnemyState::Attack;
				for (const AMindEnemy* Other : Horde.Living)
				{
					bPiled |= Goblin != Other && FVector::Dist2D(Goblin->GetFeet(), Other->GetFeet()) < 40.0;
				}
			}
			Most = FMath::Max(Most, Attacking);
			Piled = bPiled ? Piled + 1.0 / Rate : 0.0;
			LongestPile = FMath::Max(LongestPile, Piled);
		}
		Arena.Check(Most == Horde.GetRank().Queue.Melee, TEXT("só atacam juntos quantos a dificuldade deixa"), FString::FromInt(Most));
		Arena.Check(Struck >= 3, TEXT("a fila anda: vários ataques em 8 s"), FString::FromInt(Struck));
		Arena.Check(LongestPile < 0.6, TEXT("os corpos não se amontoam"), FString::Printf(TEXT("%.2f s"), LongestPile));

		Arena.Hero->TakeHit(9999.0, EMindHitKind::Heavy, FVector::ZeroVector, 0.0);
		Arena.Run(4.0);
		Arena.Check(!Arena.Hero->IsAlive() && Cheers >= 5, TEXT("comemoram a queda do herói"), FString::FromInt(Cheers));
	}
	return true;
}

#endif
