#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/MindDummy.h"
#include "Combat/MindGuns.h"
#include "Combat/MindRequiem.h"
#include "Combat/MindTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/MindStage.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Engine/World.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

namespace
{
	const TCHAR* SwordIds[] = { TEXT("sword_1m"), TEXT("sword_2m"), TEXT("sword_heavy") };

	/** Aponta a linha de tiro para um ponto. */
	void LookAt(AMindHero& Hero, const FVector& At)
	{
		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			FVector Origin, Direction;
			Hero.GetAim(Origin, Direction);
			Hero.View = (At - Origin).Rotation();
		}
	}
}

/** test_vida: apanhar, cair, levantar, curar e esquivar no último instante. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindLifeTest, "ProjetoMind.Guerreiro.Vida", MindGameTestFlags)
bool FMindLifeTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		const auto Strike = [&](double Amount, EMindHitKind Kind, double Push) { return Hero.TakeHit(Amount, Kind, Hero.GetFeet() + FVector(0.0, -100.0, 0.0), Push); };
		const auto Expose = [&]
		{
			Hero.Heal(9999.0);
			Hero.Invulnerable = 0.0;
			Arena.Step();
		};
		Arena.Reset();
		Expose();
		Arena.Near(Hero.GetMaxHp(), 130.0, 0.1, TEXT("o Guerreiro tem 130 de vida"));
		Arena.Check(Strike(20.0, EMindHitKind::Normal, 200.0) && Hero.GetHp() == 110.0, TEXT("um golpe tira vida"), FString::SanitizeFloat(Hero.GetHp()));
		Arena.Check(!Strike(20.0, EMindHitKind::Normal, 200.0), TEXT("breve proteção depois de apanhar"));
		Arena.Run(0.5);
		Strike(20.0, EMindHitKind::Heavy, 600.0);
		Arena.Check(Hero.IsStunned(), TEXT("golpe pesado derruba"));
		const double Before = Hero.GetFeet().Y;
		Hero.Combat().PressAttack();
		Arena.Step();
		Arena.Check(!Hero.Combat().IsBusy(), TEXT("caído não ataca"));
		Arena.Run(1.3);
		Arena.Check(!Hero.IsStunned() && Hero.GetFeet().Y > Before + 30.0, TEXT("foi empurrado e levantou"), FString::Printf(TEXT("%.0f cm"), Hero.GetFeet().Y - Before));
		Hero.Heal(9999.0);
		Arena.Near(Hero.GetHp(), Hero.GetMaxHp(), 0.01, TEXT("a cura para no máximo"));

		Arena.Reset();
		Expose();
		int32 Told = 0;
		const FDelegateHandle Handle = Hero.OnEvaded.AddLambda([&](const FVector&) { ++Told; });
		const double Points = Hero.Combat().GetPoints();
		Arena.Hold(0.0, -1.0);
		Hero.PressDash();
		Arena.Run(0.05);
		Arena.Check(!Strike(40.0, EMindHitKind::Heavy, 500.0) && Hero.GetHp() == Hero.GetMaxHp(), TEXT("a esquiva atravessa o golpe"));
		Arena.Check(Told == 1 && Hero.Combat().GetPoints() >= Points + 5.9, TEXT("esquiva perfeita rende pontos de combo"), FString::Printf(TEXT("%d, %.1f"), Told, Hero.Combat().GetPoints() - Points));
		Hero.OnEvaded.Remove(Handle);
		Arena.Hold(0.0);
		Arena.Run(1.2);

		// nenhuma espada absorve dano
		for (const TCHAR* Id : SwordIds)
		{
			Hero.Equip(Id);
			Expose();
			Strike(50.0, EMindHitKind::Normal, 0.0);
			Arena.Near(Hero.GetMaxHp() - Hero.GetHp(), 50.0, 0.01, FString(Id) + TEXT(": dano recebido"));
		}
	}
	return true;
}

/** test_armas: trocar de espada no meio da luta. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindSwordsTest, "ProjetoMind.Guerreiro.Armas", MindGameTestFlags)
bool FMindSwordsTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		Arena.AddDummy(FVector(0.0, -250.0, 0.0), 1000);
		TArray<FName> Seen;
		Hero.OnEquipped.AddLambda([&](const UMindWeaponData& Weapon) { Seen.Add(Weapon.Id); });
		for (int32 Turn = 0; Turn < 3; ++Turn)
		{
			Hero.CycleWeapon(1);
		}
		Hero.CycleWeapon(-1);
		Arena.Check(Seen == TArray<FName>{ TEXT("sword_heavy"), TEXT("sword_1m"), TEXT("sword_2m"), TEXT("sword_1m") }, TEXT("a roda do mouse passa pelas três espadas"), FString::JoinBy(Seen, TEXT(", "), [](FName Name) { return Name.ToString(); }));

		// trocar no meio do golpe perde o golpe, mas não as recargas nem o combo contado
		Hero.Combat().PressSkill(EMindSkill::Launcher);
		Arena.Run(0.04);
		Hero.CycleWeapon(1);
		Arena.Run(0.3);
		Arena.Check(Arena.Hits.IsEmpty(), TEXT("a espada trocada não acerta mais"));
		Arena.Check(Hero.Combat().GetCooldown(EMindSkill::Launcher) > 2.7, TEXT("a recarga continua"));

		Arena.Reset();
		Hero.bControlEnabled = false;
		const FName Before = Hero.GetWeapon().Id;
		Hero.CycleWeapon(1);
		Arena.Check(Hero.GetWeapon().Id == Before, TEXT("sem controle não troca de arma"));
		Hero.bControlEnabled = true;
	}
	return true;
}

/** test_pistolas */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindGunsTest, "ProjetoMind.Guerreiro.Pistolas", MindGameTestFlags)
bool FMindGunsTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		UMindTarget& Target = Arena.AddDummy(FVector(0.0, -900.0, 0.0), 5000).GetTarget();
		TArray<int32> Sides;
		int32 Walls = 0;
		Hero.Guns().OnShot.AddLambda([&](int32 Side, const FVector&, const FMindAim& Aim)
		{
			Sides.Add(Side);
			Walls += Aim.bScenery;
		});

		// segurar o gatilho: cadência certa em qualquer taxa de quadros, uma mão de cada vez
		LookAt(Hero, Target.GetCenter());
		Hero.Combat().bTrigger = true;
		Arena.Run(2.0);
		const int32 Expected = 1 + FMath::FloorToInt32(2.0 / MindData::Rules().Warrior.PistolCooldown);
		Arena.Check(FMath::Abs(Sides.Num() - Expected) <= 1, TEXT("tiros em 2 s"), FString::Printf(TEXT("%d, esperado %d"), Sides.Num(), Expected));
		bool bAlternate = Sides.Num() > 1 && Sides[0] == 0;
		for (int32 Index = 1; Index < Sides.Num(); ++Index)
		{
			bAlternate &= Sides[Index] != Sides[Index - 1];
		}
		Arena.Check(bAlternate, TEXT("as mãos se alternam, começando pela esquerda"));
		Arena.Check(Arena.Hits.Num() == Sides.Num() && Target.Hp == 5000 - 12 * Sides.Num(), TEXT("cada tiro acerta com 12 de dano"), FString::Printf(TEXT("%d acertos, vida %d"), Arena.Hits.Num(), Target.Hp));

		// os braços: canos à frente do peito, na linha da mira
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FTransform Gun = Hero.HandGuns[Side]->GetComponentTransform();
			const FVector Barrel = Gun.GetUnitAxis(EAxis::X);
			const FVector Muzzle = Hero.GetMuzzle(Side);
			const FVector Ahead = Muzzle - Hero.GetChest();
			const double Off = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Barrel, (Hero.Guns().GetAimPoint() - Muzzle).GetSafeNormal())));
			Arena.Check(FVector::DotProduct(Ahead, Hero.GetActorForwardVector()) > 60.0, TEXT("a pistola está à frente do corpo"), FString::Printf(TEXT("mão %d, a %s do peito"), Side, *Ahead.ToCompactString()));
			Arena.Check(Off < 24.0, TEXT("o cano aponta para a mira"), FString::Printf(TEXT("mão %d, %.1f graus"), Side, Off));
			Arena.Check(Hero.HandGuns[Side]->IsVisible() && !Hero.HolsterGuns[Side]->IsVisible(), TEXT("a pistola saiu do coldre"));
		}
		Hero.Combat().bTrigger = false;
		Arena.Run(1.2);
		Arena.Check(!Hero.Guns().IsAiming() && !Hero.HandGuns[0]->IsVisible() && Hero.HolsterGuns[0]->IsVisible(), TEXT("solto o gatilho, as pistolas voltam aos coldres"));

		// quem está atrás do herói, entre ele e a câmera, não é alvo; a parede para o tiro
		Arena.Reset(FVector::ZeroVector, 90.0);
		UMindTarget& Behind = Arena.AddDummy(FVector(-30.0, -230.0, 0.0), 1000).GetTarget();
		Hero.Combat().bTrigger = true;
		Arena.Run(0.5);
		Hero.Combat().bTrigger = false;
		Arena.Check(Behind.Hp == 1000, TEXT("quem está atrás do herói não leva o tiro"), FString::FromInt(Behind.Hp));
		Arena.Reset(FVector(400.0, 1500.0, 0.0), 0.0);
		Walls = 0;
		UMindTarget& Hidden = Arena.AddDummy(FVector(1400.0, 1500.0, 0.0), 1000).GetTarget();
		LookAt(Hero, Hidden.GetCenter());
		Hero.Combat().bTrigger = true;
		Arena.Run(0.5);
		Hero.Combat().bTrigger = false;
		Arena.Check(Hidden.Hp == 1000 && Walls >= 3, TEXT("a parede para o tiro"), FString::Printf(TEXT("%d tiros na parede"), Walls));

		// com o tiro preso, a espada fica na mão até o golpe acertar
		UMindTarget& Near = Arena.AddDummy(FVector(0.0, -2250.0, 0.0), 5000).GetTarget();
		for (const TCHAR* Id : SwordIds)
		{
			Hero.Equip(Id);
			Arena.Reset(FVector(0.0, -2000.0, 0.0));
			LookAt(Hero, Near.GetCenter());
			Hero.Combat().bTrigger = true;
			Arena.Run(0.5);
			int32 Bare = 0;
			int32 Swings = 0;
			for (int32 Left = FMath::RoundToInt32(1.5 * Rate); Left > 0; --Left)
			{
				Hero.Combat().PressAttack();
				Arena.Step();
				Swings += Hero.Combat().IsSwinging();
				Bare += Hero.Combat().IsSwinging() && !Hero.IsWeaponInHand();
			}
			Hero.Combat().bTrigger = false;
			Arena.Check(Swings > 0 && Bare == 0, FString::Printf(TEXT("golpe com o tiro preso, %s: a espada não some da mão"), Id), FString::Printf(TEXT("%d de %d quadros"), Bare, Swings));
		}
	}
	return true;
}

/** Rajada e Onda Carmesim. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindWarriorSkillsTest, "ProjetoMind.Guerreiro.Habilidades", MindGameTestFlags)
bool FMindWarriorSkillsTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		UMindTarget& First = Arena.AddDummy(FVector(0.0, -500.0, 0.0), 5000).GetTarget();
		UMindTarget& Second = Arena.AddDummy(FVector(60.0, -1100.0, 0.0), 5000).GetTarget();
		UMindTarget& Aside = Arena.AddDummy(FVector(600.0, -800.0, 0.0), 5000).GetTarget();

		LookAt(Hero, First.GetCenter());
		Hero.Combat().PressSkill(EMindSkill::Barrage);
		Arena.Run(0.6);
		Arena.Check(Arena.Hits.Num() == 6 && First.Hp == 5000 - 6 * 12, TEXT("a Rajada dá seis tiros"), FString::FromInt(Arena.Hits.Num()));
		Arena.Near(Hero.Combat().GetCooldown(EMindSkill::Barrage), 5.5 - 0.6, 1.5 / Rate, TEXT("recarga da Rajada"));

		// a onda corta quem está no caminho, uma vez cada, e passa adiante
		First.Restore();
		Arena.Reset();
		for (const TCHAR* Id : { TEXT("sword_1m"), TEXT("sword_heavy"), TEXT("sword_2m") })
		{
			Arena.Reset();
			Hero.Equip(Id);
			First.Restore();
			Second.Restore();
			Hero.Combat().PressSkill(EMindSkill::Wave);
			Arena.Run(1.5);
			// dano fixo: não depende da espada
			Arena.Check(First.Hp == 5000 - 42 && Second.Hp == 5000 - 42 && Aside.Hp == 5000, TEXT("a Onda acerta uma vez cada um que está no caminho"), FString::Printf(TEXT("%s: %d, %d, %d"), Id, First.Hp, Second.Hp, Aside.Hp));
			Arena.Check(Hero.Combat().GetWaves().IsEmpty(), TEXT("a Onda se desfaz"));
		}

		// golpes no ar com a espada leve não seguram o herói para sempre, atirando ou não
		Hero.Equip(TEXT("sword_1m"));
		Arena.Reset(FVector(3000.0, 0.0, 0.0));
		Hero.PressJump();
		Arena.Run(0.35);
		double Air = 0.35;
		while (!Hero.Movement().IsMovingOnGround() && Air < 8.0)
		{
			Hero.Combat().PressAttack();
			Arena.Step();
			Air += 1.0 / Rate;
		}
		Arena.Check(Air < 3.0, TEXT("espada de 1 m: golpear no ar não segura o herói para sempre"), FString::Printf(TEXT("%.2f s"), Air));
	}
	return true;
}

/** test_especiais, a parte do Guerreiro. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindRequiemTest, "ProjetoMind.Guerreiro.Requiem", MindGameTestFlags)
bool FMindRequiemTest::RunTest(const FString&)
{
	const FMindRequiemRules& Rules = MindData::Rules().Requiem;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		const UMindStage& Stage = UMindStage::Get(Arena.World());
		UMindTarget& Target = Arena.AddDummy(FVector(0.0, -500.0, 0.0), 5000).GetTarget();
		UMindTarget& Far = Arena.AddDummy(FVector(0.0, 1800.0, 0.0), 5000).GetTarget();
		int32 Denied = 0;
		int32 Ready = 0;
		TArray<EMindRequiemBeat> Beats;
		Hero.Combat().OnSkillDenied.AddLambda([&](EMindSkill) { ++Denied; });
		Hero.Combat().OnSpecialReady.AddLambda([&] { ++Ready; });
		Hero.Requiem().OnBeat.AddLambda([&](EMindRequiemBeat Beat, const FVector&, const FVector&) { Beats.Add(Beat); });

		Hero.Combat().AddPoints(99.0);
		Hero.Combat().PressSkill(EMindSkill::Special);
		Arena.Check(Denied == 1 && !Hero.Combat().IsInSpecial() && Ready == 0, TEXT("sem todos os pontos o especial não sai"));
		Hero.Combat().AddPoints(5.0);
		Arena.Check(Ready == 1 && Hero.Combat().IsSpecialFull(), TEXT("avisa quando o especial está pronto"));

		// no ar, para também conferir que ele volta ao chão
		Hero.PressJump();
		Arena.Run(0.3);
		const FVector From = Hero.GetFeet();
		Hero.Combat().PressSkill(EMindSkill::Special);
		Arena.Check(Hero.Combat().IsInSpecial() && Hero.Combat().GetPoints() == 0.0, TEXT("o especial gasta todos os pontos"));
		Arena.Run(1.0);
		Arena.Check(Stage.EnemyTime == 0.0 && Stage.Noir == 1.0 && Stage.Cine > 0.9, TEXT("os inimigos param, a cor some e a câmera se afasta"));
		Arena.Check(!Hero.GetMesh()->IsVisible() && !Hero.TakeHit(50.0, EMindHitKind::Heavy, FVector::ZeroVector, 1.0, nullptr), TEXT("sumido, nada o atinge"));
		Hero.PressJump();
		Hero.PressDash();
		Hero.Combat().PressAttack();
		Arena.Check(FVector::Dist(Hero.GetFeet(), From) < 1.0, TEXT("o herói não obedece durante o especial"));
		Arena.Run(1.2);
		Arena.Check(Hero.GetMesh()->IsVisible() && Hero.GetFeet().Z < 1.0, TEXT("reaparece no chão mesmo se usado no ar"), Hero.GetFeet().ToCompactString());
		const int32 Cuts = Beats.FilterByPredicate([](EMindRequiemBeat Beat) { return Beat == EMindRequiemBeat::Cut; }).Num();
		Arena.Check(Cuts == Rules.Slashes, TEXT("número de cortes"), FString::FromInt(Cuts));
		const int32 Ticks = Arena.Hits.Num();
		Arena.Check(Ticks >= 9 && Target.Hp == 5000 - Ticks * Rules.SlashDamage, TEXT("os cortes atravessam o alvo"), FString::Printf(TEXT("%d cortes, vida %d"), Ticks, Target.Hp));
		Arena.Run(0.5);
		Arena.Check(Arena.Hits.Num() == Ticks + 1 && Arena.Hits.Last().Kind == EMindHitKind::Heavy && Arena.Hits.Last().Damage == Rules.FinalDamage, TEXT("no estalo todos os cortes se abrem"));
		Arena.Check(Target.Height > 25.0, TEXT("o golpe final lança o alvo"), FString::SanitizeFloat(Target.Height));
		Arena.Check(Far.Hp == 5000, TEXT("quem está longe demais escapa"));
		Arena.Check(Hero.Combat().GetPoints() == 0.0, TEXT("o especial não se recarrega sozinho"));
		Arena.Run(0.7);
		Arena.Check(!Hero.Combat().IsInSpecial() && !Hero.IsGhost() && Stage.Noir == 0.0 && Stage.Cine == 0.0 && Stage.EnemyTime == 1.0, TEXT("tudo volta ao normal no fim"));

		// interrompido no meio, não sobra nada
		Hero.Combat().AddPoints(1000.0);
		Hero.Combat().PressSkill(EMindSkill::Special);
		Arena.Run(1.0);
		Hero.Revive();
		Arena.Step();
		Arena.Check(!Hero.Combat().IsInSpecial() && !Hero.IsGhost() && Hero.GetMesh()->IsVisible() && Stage.EnemyTime == 1.0 && Stage.Noir == 0.0, TEXT("recomeçar no meio do especial não deixa rastro"));
		Hero.PressJump();
		Arena.Run(0.2);
		Arena.Check(Hero.GetFeet().Z > 50.0, TEXT("e o herói volta a obedecer"));
	}
	return true;
}

#endif
