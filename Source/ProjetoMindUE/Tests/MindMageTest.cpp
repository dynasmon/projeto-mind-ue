#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/MindEclipse.h"
#include "Combat/MindMage.h"
#include "Combat/MindTarget.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/MindMath.h"
#include "Core/MindPresentation.h"
#include "Core/MindStage.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Enemies/MindEnemy.h"
#include "Engine/World.h"
#include "Fx/MindFx.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Horde/MindHorde.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

namespace
{
	const FName FocusIds[] = { MindFocus::Staff, MindFocus::Ring, MindFocus::Glove };
	const EMindSkill Skills[] = { EMindSkill::Launcher, EMindSkill::Spin, EMindSkill::Barrage, EMindSkill::Wave };
	const FVector StartFeet(0.0, 400.0, 0.0);
	constexpr int32 Endless = 100000;

	/** Aponta a mira para um ponto. */
	void LookAt(AMindHero& Hero, const FVector& At)
	{
		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			FVector Origin, Direction;
			Hero.GetAim(Origin, Direction);
			Hero.View = (At - Origin).Rotation();
		}
	}

	/** Um inimigo de pé, com vida de sobra e que não ataca. */
	AMindEnemy& AddFoe(FMindArena& Arena, FName Class, const FVector& Feet)
	{
		const FVector ToHero = MindMath::Flat(Arena.Hero->GetFeet() - Feet).GetSafeNormal();
		AMindEnemy& Foe = UMindHorde::Get(Arena.World()).Spawn(Class, Feet, ToHero);
		Foe.Wait(999.0);
		Foe.GetTarget().MaxHp = Foe.GetTarget().Hp = Endless;
		Arena.RunUntil([&] { return Foe.GetState() == EMindEnemyState::Hunt; }, 2.0);
		Foe.PlaceAt(Feet, MindMath::YawOf(ToHero));
		return Foe;
	}

	/** Um campo cercado, com postes, muretas, degraus e muralhas ao acaso. */
	struct FRuins
	{
		static constexpr double Half = 1200.0;

		FMindArena& Arena;
		FRandomStream Random = FRandomStream(22);
		const FVector Middle = FVector(-6000.0, 0.0, 0.0);

		explicit FRuins(FMindArena& InArena)
			: Arena(InArena)
		{
			for (const FVector2D& Turn : { FVector2D(1.0, 0.0), FVector2D(-1.0, 0.0), FVector2D(0.0, 1.0), FVector2D(0.0, -1.0) })
			{
				const FVector Out(Turn, 0.0);
				Arena.AddBox(Middle + Out * (Half + 20.0), FVector(FMath::Abs(Turn.X) > 0.5 ? 40.0 : 2.0 * Half + 80.0, FMath::Abs(Turn.Y) > 0.5 ? 40.0 : 2.0 * Half + 80.0, 900.0), TEXT("PracaParede"));
			}
			for (int32 Index = 0; Index < 70; ++Index)
			{
				const FVector At = Pick(0.0);
				const bool bPost = Index % 3 == 0;
				const double Tall = Index % 5 == 0 ? Random.FRandRange(10.0, 60.0) : Random.FRandRange(60.0, 420.0);
				Arena.AddBox(At, bPost ? FVector(16.0, 16.0, 420.0) : FVector(Random.FRandRange(30.0, 260.0), Random.FRandRange(30.0, 260.0), Tall), TEXT("Praca"));
			}
		}

		FVector Pick(double Height)
		{
			return Middle + FVector(Random.FRandRange(-Half, Half), Random.FRandRange(-Half, Half), Height);
		}

		/** O corpo do herói cabe inteiro com os pés aqui. Encostar não conta. */
		bool Fits(const FVector& Feet) const { return !Touches(Feet, 1.0f); }
		/** Os pés apoiados em algo. */
		bool IsHeld(const FVector& Feet) const { return Touches(Feet - FVector(0.0, 0.0, 10.0), 0.0f); }

		bool Touches(const FVector& Feet, float Slack) const
		{
			const UCapsuleComponent& Capsule = *Arena.Hero->GetCapsuleComponent();
			const FCollisionShape Body = FCollisionShape::MakeCapsule(Capsule.GetScaledCapsuleRadius() - Slack, Capsule.GetScaledCapsuleHalfHeight() - Slack);
			return Arena.World().OverlapAnyTestByObjectType(Feet + FVector(0.0, 0.0, Capsule.GetScaledCapsuleHalfHeight() + UMindHeroMovement::GetFloorGap()), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), Body);
		}
	};

	/** O mesmo, parado como estátua: nada o tira do lugar, para contar só o dano. */
	AMindEnemy& AddStatue(FMindArena& Arena, const FVector& Feet)
	{
		AMindEnemy& Foe = AddFoe(Arena, TEXT("ork_bruto"), Feet);
		Foe.SetActorTickEnabled(false);
		Foe.GetCharacterMovement()->SetComponentTickEnabled(false);
		return Foe;
	}

	/** Dano total e quantos foram atingidos. */
	struct FVolley
	{
		int32 Damage = 0;
		int32 Targets = 0;

		static FVolley Of(const TArray<FMindHit>& Hits, FName Attack)
		{
			FVolley Volley;
			TSet<const UMindTarget*> Struck;
			for (const FMindHit& Hit : Hits)
			{
				if (Hit.Attack == Attack)
				{
					Volley.Damage += Hit.Damage;
					Struck.Add(Hit.Target);
				}
			}
			Volley.Targets = Struck.Num();
			return Volley;
		}
	};

	/** O que cada golpe e magia faz no original contra o mesmo trio parado, medido com os testes dele. */
	const TMap<FName, FVolley> Original = {
		{ TEXT("lua1"), { 81, 3 } }, { TEXT("lua2"), { 81, 3 } }, { TEXT("plenilunio"), { 162, 3 } }, { TEXT("minguante"), { 105, 3 } },
		{ TEXT("colunas"), { 129, 3 } }, { TEXT("orbita"), { 364, 3 } }, { TEXT("eclipse"), { 336, 3 } }, { TEXT("luar"), { 176, 2 } },
		{ TEXT("agulhas1"), { 30, 1 } }, { TEXT("agulhas2"), { 40, 1 } }, { TEXT("chicote"), { 102, 3 } }, { TEXT("espinhal"), { 147, 3 } }, { TEXT("rosa"), { 108, 3 } },
		{ TEXT("empalar"), { 153, 3 } }, { TEXT("valsa"), { 174, 3 } }, { TEXT("correntes"), { 180, 3 } }, { TEXT("lanca"), { 294, 3 } }, { TEXT("agulha"), { 121, 1 } },
		{ TEXT("garra1"), { 87, 3 } }, { TEXT("garra2"), { 96, 3 } }, { TEXT("palma"), { 114, 3 } }, { TEXT("trovao"), { 171, 3 } }, { TEXT("investida"), { 114, 3 } },
		{ TEXT("raio"), { 177, 3 } }, { TEXT("passo"), { 219, 3 } }, { TEXT("gaiola"), { 378, 3 } }, { TEXT("abismo"), { 285, 3 } }, { TEXT("arco"), { 198, 3 } },
	};
	/** Os cacos caem ao acaso: o original deu 369 na vez em que foi medido. */
	const FName GlassId = TEXT("vitrais");
}

/** test_mago: cada golpe, magia e canalização acerta o mesmo grupo com o mesmo dano do original, em qualquer taxa de quadros. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindSpellsTest, "ProjetoMind.Mago.Magias", MindGameTestFlags)
bool FMindSpellsTest::RunTest(const FString&)
{
	int32 Measured = 0;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		Arena.Reset(StartFeet);
		for (const FVector& Feet : { FVector(0.0, 160.0, 0.0), FVector(-130.0, 120.0, 0.0), FVector(130.0, 120.0, 0.0) })
		{
			AddStatue(Arena, Feet);
		}
		TMap<FName, int32> Casts;
		Hero.Mage().OnBeat.AddLambda([&](EMindSpellBeat Beat, const FMindAttack& Attack, const FVector&, const FVector&)
		{
			Casts.FindOrAdd(Attack.Id) += Beat == EMindSpellBeat::Cast;
		});
		const auto Judge = [&](const FMindAttack& Attack)
		{
			const FVolley Now = FVolley::Of(Arena.Hits, Attack.Id);
			const FVolley* Then = Original.Find(Attack.Id);
			Arena.Check(Then ? Now.Damage == Then->Damage && Now.Targets == Then->Targets : Attack.Id == GlassId && Now.Targets == 3 && Now.Damage >= 150 && Now.Damage <= 700,
				Attack.Id.ToString() + TEXT(": o mesmo dano do original"), FString::Printf(TEXT("%d em %d, original %d em %d"), Now.Damage, Now.Targets, Then ? Then->Damage : 369, Then ? Then->Targets : 3));
			Arena.Check(Casts.FindRef(Attack.Id) == 1, Attack.Id.ToString() + TEXT(": sai do foco uma vez"), FString::FromInt(Casts.FindRef(Attack.Id)));
			++Measured;
		};
		const auto Ready = [&](FName Focus)
		{
			Arena.Reset(StartFeet);
			Hero.Equip(Focus);
			Hero.Invulnerable = 9999.0;
			Casts.Reset();
		};
		for (const FName Focus : FocusIds)
		{
			Ready(Focus);
			const UMindWeaponData& Weapon = Hero.GetWeapon();
			for (const FMindAttack& Attack : Weapon.Combo)
			{
				// de volta ao lugar: as garras avançam
				Hero.PlaceAt(StartFeet, -90.0);
				Hero.Combat().PressAttack();
				Arena.RunUntil([&] { return !Hero.Combat().IsBusy(); }, 1.0);
			}
			Arena.Run(1.0);
			for (const FMindAttack& Attack : Weapon.Combo)
			{
				Judge(Attack);
			}

			Ready(Focus);
			Hero.Combat().HandleDash();
			Hero.Combat().PressAttack();
			Arena.Run(1.6);
			Judge(Weapon.Starter.GetValue());

			for (int32 Index = 0; Index < Weapon.Skills.Num(); ++Index)
			{
				Ready(Focus);
				Hero.Combat().PressSkill(Skills[Index]);
				Arena.Run(4.2);
				Judge(Weapon.Skills[Index]);
				Arena.Check(Hero.Combat().GetCooldown(Skills[Index]) > 0.0 || Weapon.Skills[Index].Cooldown < 4.3, Weapon.Skills[Index].Id.ToString() + TEXT(": entra em recarga"));
			}

			Ready(Focus);
			Hero.Combat().bTrigger = true;
			Arena.Run(1.5);
			Arena.Check(Hero.Mage().IsChanneling() && Hero.Combat().IsAiming(), Weapon.Channel->Id.ToString() + TEXT(": canaliza com o botão preso"));
			Hero.Combat().bTrigger = false;
			Arena.Run(0.4);
			Arena.Check(!Hero.Mage().IsChanneling() && Hero.Mage().GetLive().IsEmpty(), Weapon.Channel->Id.ToString() + TEXT(": soltar encerra a magia"));
			Judge(Weapon.Channel.GetValue());
		}
	}
	return TestEqual(TEXT("11 golpes, 3 iniciadores, 12 magias e 3 canalizações em cada taxa"), Measured, 29 * static_cast<int32>(UE_ARRAY_COUNT(MindTestRates)));
}

/** test_classes: armas próprias de cada classe, e a troca no meio de tudo. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindClassesTest, "ProjetoMind.Mago.Classes", MindGameTestFlags)
bool FMindClassesTest::RunTest(const FString&)
{
	const UMindRules& Rules = MindData::Rules();
	TSet<FName> Names;
	int32 Count = 0;
	for (const FName Id : Rules.Player.Weapons)
	{
		const UMindWeaponData& Weapon = MindData::Weapon(Id);
		TestTrue(Id.ToString() + TEXT(": combo e iniciador próprios"), Weapon.Combo.Num() >= 3 && Weapon.Starter.IsSet());
		if (Weapon.HeroClass == EMindHeroClass::Mage)
		{
			TestTrue(Id.ToString() + TEXT(": quatro magias e uma canalizada"), Weapon.Skills.Num() == 4 && Weapon.Channel.IsSet());
			TArray<FMindAttack> All = Weapon.Combo;
			All.Append(Weapon.Skills);
			All.Add(Weapon.Starter.GetValue());
			All.Add(Weapon.Channel.GetValue());
			Count += All.Num();
			for (const FMindAttack& Attack : All)
			{
				Names.Add(Attack.Id);
			}
		}
	}
	TestTrue(TEXT("nenhuma magia se repete entre os focos"), Count == 29 && Names.Num() == Count);

	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		const FName Warrior = Rules.Player.Classes[EMindHeroClass::Warrior].Weapon;
		Arena.AddDummy(FVector(0.0, -300.0, 0.0), 100000);
		Arena.Reset();
		Arena.Check(!Hero.IsMage() && Hero.GetWeapon().Id == Warrior && Hero.HasPistols(), TEXT("começa como Guerreiro"));

		// a vida mantém a proporção; o combo e os pontos ficam, as recargas não
		Hero.Invulnerable = 0.0;
		Hero.TakeHit(65.0, EMindHitKind::Normal, FVector(0.0, 100.0, 0.0), 0.0);
		Hero.Combat().AddPoints(30.0);
		Hero.Combat().PressSkill(EMindSkill::Launcher);
		Arena.Run(0.6);
		const double Points = Hero.Combat().GetPoints();
		const int32 Combo = Hero.Combat().GetCombo();
		Hero.CycleWeapon(1);
		const FName Sword = Hero.GetWeapon().Id;
		Hero.SetHeroClass(EMindHeroClass::Mage);
		Arena.Near(Hero.GetMaxHp(), 115.0, 0.01, TEXT("o Mago tem 115 de vida"));
		Arena.Near(Hero.GetHp(), 57.5, 0.01, TEXT("a vida mantém a proporção"));
		Arena.Check(Combo > 0 && Hero.Combat().GetCombo() == Combo && Hero.Combat().GetPoints() == Points && Hero.Combat().GetCooldown(EMindSkill::Launcher) == 0.0, TEXT("combo e pontos ficam, recargas zeram"));

		// três focos próprios; cada classe lembra a última arma
		TArray<FName> Seen = { Hero.GetWeapon().Id };
		for (int32 Turn = 0; Turn < 2; ++Turn)
		{
			Hero.CycleWeapon(1);
			Seen.Add(Hero.GetWeapon().Id);
		}
		Arena.Check(Seen == TArray<FName>(FocusIds, UE_ARRAY_COUNT(FocusIds)), TEXT("a roda do mouse passa pelos três focos"), FString::JoinBy(Seen, TEXT(", "), [](FName Name) { return Name.ToString(); }));
		Hero.SetHeroClass(EMindHeroClass::Warrior);
		Arena.Check(Hero.GetWeapon().Id == Sword && Hero.GetMaxHp() == 130.0, TEXT("o Guerreiro volta com a última espada"), Hero.GetWeapon().Id.ToString());
		Hero.SetHeroClass(EMindHeroClass::Mage);
		Arena.Check(Hero.GetWeapon().Id == MindFocus::Glove, TEXT("e o Mago com o último foco"), Hero.GetWeapon().Id.ToString());

		// a roupa: coldres de um, anel e manopla do outro
		const auto Shows = [&](const TCHAR* Name) { return Hero.Parts.ContainsByPredicate([&](const USkeletalMeshComponent* Part) { return Part->GetName() == Name && Part->IsVisible(); }); };
		Arena.Step();
		Arena.Check(!Hero.HasPistols() && !Hero.HolsterGuns[0]->IsVisible() && Shows(TEXT("anel")) && Shows(TEXT("luva")) && !Shows(TEXT("holster__h0")), TEXT("o Mago usa anel e manopla, sem coldre"));
		Hero.Combat().PressAttack();
		Arena.Run(0.2);
		Arena.Check(!Hero.HandWeapon->IsVisible() && Hero.BackWeapon->IsVisible(), TEXT("com a manopla em uso, o cajado fica às costas"));
		Hero.Equip(MindFocus::Staff);
		Hero.Combat().PressAttack();
		Arena.Run(0.2);
		Arena.Check(Hero.HandWeapon->IsVisible() && !Hero.BackWeapon->IsVisible(), TEXT("com o cajado em uso, ele vai para a mão"));

		// trocar no meio da magia não deixa nada preso
		for (const double Late : { 2.0 / Rate, 0.35 })
		{
			Arena.Reset();
			Hero.SetHeroClass(EMindHeroClass::Mage);
			Hero.Equip(MindFocus::Staff);
			Hero.Combat().PressSkill(EMindSkill::Wave);
			Arena.Run(Late);
			Hero.SetHeroClass(EMindHeroClass::Warrior);
			Arena.Check(!Hero.Combat().IsBusy() && Hero.Mage().GetLive().IsEmpty(), TEXT("trocar de classe interrompe a magia"));
			Arena.Run(0.8);
			Arena.Check(Arena.Hits.IsEmpty(), TEXT("e ela não acerta mais ninguém"));
			Arena.Check(Shows(TEXT("holster__h0")) && !Shows(TEXT("anel")) && !Shows(TEXT("luva")) && Hero.HolsterGuns[0]->IsVisible(), TEXT("o Guerreiro volta com o coldre"));
		}
	}
	return true;
}

/** Do test_vida, a parte do Mago: a manopla e as luas em órbita seguram parte do golpe. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindGuardTest, "ProjetoMind.Mago.Vida", MindGameTestFlags)
bool FMindGuardTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		double Absorbed = 0.0;
		Hero.OnHurt.AddLambda([&](const FMindHurt& Hurt) { Absorbed = Hurt.Absorbed; });
		const auto Measure = [&]
		{
			Hero.Heal(9999.0);
			Hero.Invulnerable = 0.0;
			Hero.TakeHit(50.0, EMindHitKind::Normal, Hero.GetFeet() + FVector(0.0, -100.0, 0.0), 0.0);
			return Hero.GetMaxHp() - Hero.GetHp();
		};
		for (const FName Focus : FocusIds)
		{
			Arena.Reset();
			Hero.Equip(Focus);
			const double Taken = Focus == MindFocus::Glove ? 41.0 : 50.0;
			Arena.Near(Measure(), Taken, 0.01, Focus.ToString() + TEXT(": dano recebido"));
			Arena.Near(Absorbed, 50.0 - Taken, 0.01, Focus.ToString() + TEXT(": dano absorvido"));
		}
		Arena.Reset();
		Hero.Equip(MindFocus::Staff);
		Hero.Combat().PressSkill(EMindSkill::Spin);
		Arena.Run(1.0);
		Arena.Near(Measure(), 32.5, 0.01, TEXT("as luas em órbita seguram 35%"));
		Arena.Run(5.0);
		Arena.Check(Hero.Mage().GetLive().IsEmpty(), TEXT("a órbita acaba"));
		Arena.Near(Measure(), 50.0, 0.01, TEXT("sem as luas, o golpe entra inteiro"));
	}
	return true;
}

/** CORRECOES.md, nº 1: outra magia apertada antes de a primeira sair não apaga a primeira. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindSpellQueueTest, "ProjetoMind.Mago.Fila", MindGameTestFlags)
bool FMindSpellQueueTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		TArray<FName> Casts;
		Hero.Mage().OnBeat.AddLambda([&](EMindSpellBeat Beat, const FMindAttack& Attack, const FVector&, const FVector&)
		{
			if (Beat == EMindSpellBeat::Cast)
			{
				Casts.Add(Attack.Id);
			}
		});
		for (const FName Focus : FocusIds)
		{
			Arena.Reset();
			Hero.Equip(Focus);
			Casts.Reset();
			TArray<FName> Asked = { Hero.GetWeapon().Combo[0].Id };
			Hero.Combat().PressAttack();
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Skills); ++Index)
			{
				Arena.Run(0.05);
				Hero.Combat().PressSkill(Skills[Index]);
				Asked.Add(Hero.GetWeapon().Skills[Index].Id);
				Arena.Check(Hero.Combat().GetCooldown(Skills[Index]) > 0.0, TEXT("a recarga foi gasta"));
			}
			// esquivar também não perde a última
			Arena.Run(0.05);
			Hero.Combat().HandleDash();
			Arena.Check(Casts == Asked, Focus.ToString() + TEXT(": cada recarga gasta lança a sua magia"), FString::JoinBy(Casts, TEXT(", "), [](FName Name) { return Name.ToString(); }));
			Arena.Run(6.0);
			Arena.Check(Hero.Mage().GetLive().IsEmpty() && !Hero.Combat().IsBusy(), TEXT("todas acabam"));
		}
	}
	return true;
}

/** Anel da Rosa: devolve parte do dano como vida, com teto por segundo. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindLifestealTest, "ProjetoMind.Mago.Anel", MindGameTestFlags)
bool FMindLifestealTest::RunTest(const FString&)
{
	const FMindMageRules& Rules = MindData::Rules().Mage;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		const auto Weaken = [&]
		{
			Arena.Reset(StartFeet);
			Hero.Equip(MindFocus::Ring);
			Hero.Invulnerable = 0.0;
			Hero.TakeHit(Hero.GetHp() - 40.0, EMindHitKind::Normal, FVector::ZeroVector, 0.0);
			Hero.Invulnerable = 9999.0;
			Arena.Hits.Reset();
		};
		for (const FVector& Feet : { FVector(0.0, -100.0, 0.0), FVector(-150.0, -180.0, 0.0), FVector(150.0, -180.0, 0.0) })
		{
			AddStatue(Arena, Feet);
		}
		Weaken();
		Hero.Combat().PressSkill(EMindSkill::Launcher);
		Arena.Run(2.0);
		Arena.Near(Hero.GetHp(), 40.0 + 153.0 * Rules.Lifesteal, 0.02, TEXT("Empalar devolve 3,5% do dano"));

		// muito dano de uma vez: vale o teto
		Weaken();
		for (int32 Hit = 0; Hit < 20; ++Hit)
		{
			Hero.Combat().Apply(*UMindTargets::Alive(Arena.World())[0], { 200, EMindHitKind::Normal, 0.0 }, TEXT("teste"));
		}
		Arena.Near(Hero.GetHp(), 40.0 + Rules.LifestealCap, 0.01, TEXT("no máximo 9 de vida de uma vez"));
		for (int32 Left = FMath::RoundToInt32(Rate); Left > 0; --Left)
		{
			Arena.Step();
			Hero.Combat().Apply(*UMindTargets::Alive(Arena.World())[0], { 200, EMindHitKind::Normal, 0.0 }, TEXT("teste"));
		}
		Arena.Near(Hero.GetHp(), 40.0 + 2.0 * Rules.LifestealCap, 0.05, TEXT("e no máximo 9 por segundo"));

		// os outros focos não curam
		Weaken();
		Hero.Equip(MindFocus::Staff);
		const double Before = Hero.GetHp();
		Hero.Combat().PressSkill(EMindSkill::Launcher);
		Arena.Run(1.0);
		Arena.Check(!Arena.Hits.IsEmpty() && Hero.GetHp() == Before, TEXT("só o anel cura"));
	}
	return true;
}

/** Lançar outra magia durante o puxão não arrasta o sol negro para o novo alvo. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindBlackSunTest, "ProjetoMind.Mago.SolNegro", MindGameTestFlags)
bool FMindBlackSunTest::RunTest(const FString&)
{
	const FVector Fallen(0.0, -400.0, 0.0);
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		Arena.Reset(StartFeet);
		Hero.Equip(MindFocus::Staff);
		Hero.Invulnerable = 9999.0;
		FVector Held = FVector::ZeroVector;
		FVector Ground = FVector::ZeroVector;
		Hero.Mage().OnBeat.AddLambda([&](EMindSpellBeat Beat, const FMindAttack& Attack, const FVector& From, const FVector& To)
		{
			Held = Beat == EMindSpellBeat::Hold ? From : Held;
			Ground = Beat == EMindSpellBeat::Burst ? To : Ground;
		});
		LookAt(Hero, Fallen);
		Hero.Combat().PressSkill(EMindSkill::Wave);
		Arena.Run(0.1);
		AMindEnemy& Pulled = AddFoe(Arena, TEXT("ork_bruto"), Fallen + FVector(200.0, 0.0, 0.0));
		Arena.Check(Arena.RunUntil([&] { return !Held.IsZero(); }, 2.0) && FVector::Dist2D(Held, Fallen) < 10.0, TEXT("o sol para sobre o ponto da mira"), Held.ToCompactString());
		// outra mira e outra magia enquanto o sol puxa
		LookAt(Hero, FVector(900.0, 900.0, 0.0));
		Hero.Combat().PressSkill(EMindSkill::Launcher);
		Arena.Run(0.9);
		const double Gap = FVector::Dist2D(Pulled.GetFeet(), Fallen);
		Arena.Check(Gap < 160.0, TEXT("o Sol Negro continua puxando para onde caiu"), FString::Printf(TEXT("%.0f cm"), Gap));
		Arena.Run(1.0);
		Arena.Check(FVector::Dist2D(Ground, Fallen) < 10.0 && Hero.Mage().GetLive().IsEmpty(), TEXT("e desaba no mesmo ponto"), Ground.ToCompactString());
		const FVolley Volley = FVolley::Of(Arena.Hits, TEXT("eclipse"));
		Arena.Check(Volley.Damage == 64 + 6 * 8, TEXT("seis mordidas e o final"), FString::FromInt(Volley.Damage));
	}
	return true;
}

/** Correntes do Penitente: prendem os seis mais próximos, drenam e soltam quem morre. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindChainsTest, "ProjetoMind.Mago.Correntes", MindGameTestFlags)
bool FMindChainsTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		Arena.Reset(StartFeet);
		Hero.Equip(MindFocus::Ring);
		Hero.Invulnerable = 9999.0;
		// perto uns dos outros: quem quer que a mira pegue, os oito estão ao alcance
		const auto Spot = [](int32 Index) { return FVector(FMath::Cos(Index * UE_DOUBLE_TWO_PI / 8.0), FMath::Sin(Index * UE_DOUBLE_TWO_PI / 8.0), 0.0) * (110.0 + 18.0 * Index) + FVector(0.0, -300.0, 0.0); };
		TArray<AMindEnemy*> Foes;
		for (int32 Index = 0; Index < 8; ++Index)
		{
			Foes.Add(&AddFoe(Arena, Index == 0 ? TEXT("ork_bruto") : TEXT("goblin_ladino"), Spot(Index)));
		}
		Hero.PlaceAt(StartFeet, -90.0);
		LookAt(Hero, FVector(0.0, -300.0, 0.0));
		Hero.Combat().PressSkill(EMindSkill::Barrage);
		// eles andaram até o herói enquanto os outros entravam
		Arena.RunUntil([&] { return Hero.Combat().IsSwinging(); }, 1.0);
		for (int32 Index = 0; Index < Foes.Num(); ++Index)
		{
			Foes[Index]->PlaceAt(Spot(Index), 90.0);
		}
		Arena.RunUntil([&] { return !Hero.Mage().GetLive().IsEmpty(); }, 1.0);
		const FMindSpell& Chains = *Hero.Mage().GetLive()[0];
		TArray<AMindEnemy*> Bound = Foes.FilterByPredicate([](const AMindEnemy* Foe) { return Foe->IsBound(); });
		Arena.Check(Bound.Num() == 6 && Chains.Struck.Num() == 6, TEXT("prendem até seis"), FString::FromInt(Bound.Num()));
		const auto Gap = [&](const AMindEnemy* Foe) { return FVector::Dist2D(Foe->GetFeet(), Chains.Goal) - Foe->GetTarget().Shape.Radius; };
		double Farthest = -1000.0;
		double Nearest = 1000.0;
		for (const AMindEnemy* Foe : Foes)
		{
			(Foe->IsBound() ? Farthest : Nearest) = Foe->IsBound() ? FMath::Max(Farthest, Gap(Foe)) : FMath::Min(Nearest, Gap(Foe));
		}
		Arena.Check(Farthest <= Nearest + 25.0, TEXT("os mais próximos primeiro"), FString::Printf(TEXT("preso a %.0f cm, solto a %.0f"), Farthest, Nearest));

		TArray<FVector> Places;
		for (const AMindEnemy* Foe : Bound)
		{
			Places.Add(Foe->GetFeet());
		}
		// o golpe que mata solta a corrente na hora
		AMindEnemy& Victim = *Bound.Last();
		Hero.Combat().Apply(Victim.GetTarget(), { 2 * Endless, EMindHitKind::Heavy, 0.0, Victim.GetTarget().GetCenter(), FVector::ForwardVector }, TEXT("teste"));
		Arena.Run(0.5);
		Arena.Check(Chains.Struck.Num() == 5 && !Chains.Struck.Contains(&Victim.GetTarget()), TEXT("soltam quem morre"), FString::FromInt(Chains.Struck.Num()));
		Arena.Run(0.4);
		double Moved = 0.0;
		for (int32 Index = 0; Index < Bound.Num() - 1; ++Index)
		{
			Moved = FMath::Max(Moved, FVector::Dist2D(Bound[Index]->GetFeet(), Places[Index]));
		}
		Arena.Check(Moved < 60.0, TEXT("quem está preso não sai do lugar, a não ser empurrado pelos outros"), FString::Printf(TEXT("%.0f cm"), Moved));
		Arena.Run(2.0);
		Arena.Check(Hero.Mage().GetLive().IsEmpty() && !Foes.ContainsByPredicate([](const AMindEnemy* Foe) { return Foe->IsBound(); }), TEXT("no fim, todos ficam livres"));
	}
	return true;
}

/** Magia do botão secundário: o foco aponta, o herói acompanha a câmera, e outra ação a interrompe. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindChannelTest, "ProjetoMind.Mago.Canalizar", MindGameTestFlags)
bool FMindChannelTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		UMindTarget& Target = AddStatue(Arena, FVector(0.0, -600.0, 0.0)).GetTarget();
		for (const FName Focus : FocusIds)
		{
			Arena.Reset();
			Hero.Equip(Focus);
			LookAt(Hero, Target.GetCenter());
			Hero.Combat().bTrigger = true;
			Arena.Run(0.6);
			const FVector Ahead = Hero.GetFocusPoint() - Hero.GetChest();
			const FVector Way = (Hero.Mage().GetAimPoint() - Hero.GetChest()).GetSafeNormal();
			Arena.Check(FVector::DotProduct(Ahead, Hero.GetActorForwardVector()) > 45.0, Focus.ToString() + TEXT(": o foco está à frente do corpo"), Ahead.ToCompactString());
			if (Focus == MindFocus::Staff)
			{
				const FTransform Staff = Hero.HandWeapon->GetComponentTransform();
				const FVector Hand = Hero.GetMesh()->GetSocketLocation(TEXT("hand_l"));
				const double Off = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Staff.GetUnitAxis(EAxis::Z), Way)));
				const double Grip = FMath::PointDistToLine(Hand, Staff.GetUnitAxis(EAxis::Z), Staff.GetLocation());
				Arena.Check(Off < 15.0 && Grip < 14.0, TEXT("o cajado aponta para a mira, com as duas mãos"), FString::Printf(TEXT("%.0f graus, a mão a %.0f cm da haste"), Off, Grip));
			}
			// andar canalizando: mais devagar, e de frente para a mira
			Arena.Hold(0.0, 1.0);
			Arena.Run(0.5);
			Arena.Near(Hero.GetVelocity().Size2D(), 0.55 * Hero.Movement().WalkSpeed, 6.0, Focus.ToString() + TEXT(": anda a 55%"));
			Arena.Check(FMath::Abs(MindMath::Turn(Hero.GetActorRotation().Yaw, Hero.View.Yaw)) < 2.0, Focus.ToString() + TEXT(": continua de frente para a mira"));
			Arena.Hold(0.0);

			// outra magia interrompe, e o botão ainda preso retoma
			Hero.Combat().PressAttack();
			Arena.Step();
			Arena.Check(!Hero.Mage().IsChanneling(), Focus.ToString() + TEXT(": um golpe interrompe"));
			Arena.Run(1.0);
			Arena.Check(Hero.Mage().IsChanneling(), Focus.ToString() + TEXT(": e o botão preso retoma"));
			Hero.PressDash();
			Arena.Step();
			Arena.Check(!Hero.Mage().IsChanneling(), Focus.ToString() + TEXT(": a esquiva interrompe"));
			Arena.Run(0.8);
			Hero.Invulnerable = 0.0;
			Hero.TakeHit(5.0, EMindHitKind::Heavy, Hero.GetFeet() + FVector(0.0, -100.0, 0.0), 300.0);
			Arena.Step();
			Arena.Check(!Hero.Mage().IsChanneling(), Focus.ToString() + TEXT(": cair interrompe"));
			Hero.Combat().bTrigger = false;
		}
		Arena.Hits.Reset();
		Arena.Reset(FVector(400.0, 1500.0, 0.0), 0.0);

		// a parede para as três
		UMindTarget& Hidden = AddStatue(Arena, FVector(1250.0, 1500.0, 0.0)).GetTarget();
		for (const FName Focus : FocusIds)
		{
			Hero.Equip(Focus);
			LookAt(Hero, Hidden.GetCenter());
			Hero.Combat().bTrigger = true;
			Arena.Run(0.6);
			Hero.Combat().bTrigger = false;
			Arena.Run(0.3);
			if (Focus != MindFocus::Glove)
			{
				Arena.Check(Hidden.Hp == Endless, Focus.ToString() + TEXT(": não atravessa a parede"), FString::FromInt(Endless - Hidden.Hp));
			}
		}
	}
	return true;
}

/** Passo do Trovão (CORRECOES.md, nº 22): chega ao fim do alcance ou à parede, nunca dentro do cenário. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindThunderStepTest, "ProjetoMind.Mago.Passo", MindGameTestFlags)
bool FMindThunderStepTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		const auto Blink = [&](const FVector& Feet, double Yaw, double Forward, double Right)
		{
			Arena.Reset(Feet, Yaw);
			Hero.Equip(MindFocus::Glove);
			Arena.Hold(Forward, Right);
			Hero.Combat().PressSkill(EMindSkill::Spin);
			Arena.RunUntil([&] { return !Hero.Combat().IsSwinging(); }, 1.0);
			Arena.Hold(0.0);
			return Hero.GetFeet();
		};
		const double Reach = MindData::Weapon(MindFocus::Glove).Skills[1].Reach;
		const FVector Far(-3000.0, 0.0, 0.0);
		Arena.Near(FVector::Dist2D(Blink(Far, -90.0, 0.0, 0.0), Far), Reach, 1.0, TEXT("sem direção pedida, vai para onde a câmera olha"));
		Arena.Check(Hero.GetFeet().Y < Far.Y - 700.0 && Hero.Movement().IsMovingOnGround() && Hero.Invulnerable > 0.3, TEXT("chega de pé e protegido por um instante"));
		const FVector Side = Blink(Far, -90.0, 0.0, 1.0);
		Arena.Check(FMath::Abs(Side.Y - Far.Y) < 60.0 && FMath::Abs(Side.X - Far.X) > 700.0, TEXT("com direção pedida, vai para lá"), Side.ToCompactString());
		const FVector Wall = Blink(FVector(500.0, 0.0, 0.0), 0.0, 0.0, 0.0);
		Arena.Near(Wall.X, FMindArena::WallX - 36.0, 3.0, TEXT("para encostado na parede"));
		const FVector Along = Blink(FVector(900.0, 0.0, 0.0), 70.0, 0.0, 0.0);
		Arena.Check(Along.X < FMindArena::WallX - 34.0 && Along.Y > 550.0, TEXT("na diagonal, segue pela parede"), Along.ToCompactString());

		// o caminho fere quem está nele, e estoura logo depois
		UMindTarget& Crossed = AddStatue(Arena, Far + FVector(0.0, -400.0, 0.0)).GetTarget();
		Blink(Far, -90.0, 0.0, 0.0);
		Arena.Check(FVector::Dist2D(Hero.GetFeet(), Far) > Reach - 1.0, TEXT("atravessa os inimigos"));
		Arena.Run(1.0);
		Arena.Check(Endless - Crossed.Hp == 44 + 29, TEXT("fere quem estava no caminho, e o rastro estoura"), FString::FromInt(Endless - Crossed.Hp));
	}

	// ao acaso, entre postes, muretas, degraus e muralhas
	FMindArena Arena(*this, 60.0);
	AMindHero& Hero = *Arena.Hero;
	FRuins Ruins(Arena);
	int32 Uses = 0;
	int32 Inside = 0;
	int32 Escaped = 0;
	int32 Hanging = 0;
	double Travelled = 0.0;
	while (Uses < 1500)
	{
		const FVector Feet = Ruins.Pick(Uses % 7 == 0 ? 200.0 : 0.0);
		if (!Ruins.Fits(Feet))
		{
			continue;
		}
		++Uses;
		Hero.MoveTo(Feet);
		const FVector End = Hero.Movement().FindBlink(FRotator(0.0, Ruins.Random.FRandRange(0.0, 360.0), 0.0).Vector(), 800.0);
		Hero.MoveTo(End);
		Inside += !Ruins.Fits(End);
		Escaped += FMath::Max(FMath::Abs(End.X - Ruins.Middle.X), FMath::Abs(End.Y - Ruins.Middle.Y)) > FRuins::Half;
		Hanging += !Ruins.IsHeld(End);
		Travelled += FVector::Dist2D(Feet, End);
	}
	Arena.Check(Inside == 0 && Escaped == 0 && Hanging == 0, TEXT("1500 passos ao acaso: nenhum termina dentro do cenário, além dele ou no ar"), FString::Printf(TEXT("%d dentro, %d além, %d no ar"), Inside, Escaped, Hanging));
	Arena.Check(Travelled / Uses > 250.0, TEXT("e ainda assim levam longe"), FString::Printf(TEXT("%.0f cm em média"), Travelled / Uses));
	return true;
}

/** test_especiais, a parte do Mago. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindEclipseTest, "ProjetoMind.Mago.Eclipse", MindGameTestFlags)
bool FMindEclipseTest::RunTest(const FString&)
{
	const FMindEclipseRules& Rules = MindData::Rules().Eclipse;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate, false);
		AMindHero& Hero = *Arena.Hero;
		const UMindStage& Stage = UMindStage::Get(Arena.World());
		int32 Denied = 0;
		TMap<EMindEclipseBeat, int32> Beats;
		Hero.Combat().OnSkillDenied.AddLambda([&](EMindSkill) { ++Denied; });
		Hero.Eclipse().OnBeat.AddLambda([&](EMindEclipseBeat Beat, int32) { ++Beats.FindOrAdd(Beat); });
		const FVector Middle(0.0, 200.0, 0.0);
		Arena.Reset(Middle);
		Hero.Equip(MindFocus::Glove);
		TArray<AMindEnemy*> Foes;
		for (int32 Index = 0; Index < 6; ++Index)
		{
			const double Turn = UE_DOUBLE_TWO_PI * Index / 6.0;
			Foes.Add(&AddFoe(Arena, TEXT("ork_bruto"), Middle + FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.0) * 600.0));
		}
		Arena.Reset(Middle);
		Hero.Combat().PressSkill(EMindSkill::Special);
		Arena.Check(Denied == 1 && !Hero.Combat().IsInSpecial(), TEXT("sem pontos o especial não sai"));

		// a gaiola lançada antes continua durante o especial (nº 16)
		Hero.Combat().PressSkill(EMindSkill::Barrage);
		Arena.Run(0.35);
		Hero.Combat().AddPoints(1000.0);
		Hero.PressJump();
		Arena.Run(0.25);
		const FRotator View = Hero.View;
		Arena.Hits.Reset();
		Hero.Combat().PressSkill(EMindSkill::Special);
		Arena.Check(Hero.Combat().IsInSpecial() && Hero.Combat().GetPoints() == 0.0 && Hero.IsGhost(), TEXT("o especial começa e gasta os pontos"));
		Arena.Check(!Hero.Mage().GetLive().IsEmpty(), TEXT("o especial não recolhe as magias em curso"));
		Arena.Run(0.6);
		Arena.Check(!Hero.TakeHit(50.0, EMindHitKind::Heavy, FVector::ZeroVector, 500.0), TEXT("intocável durante o especial"));
		Arena.Run(0.4);
		Arena.Near(Stage.EnemyTime, 0.30, 0.001, TEXT("os inimigos ficam a 30% da velocidade"));
		Arena.Check(Stage.Noir > 0.5 && Stage.Dusk == 1.0 && Stage.Cine > 0.9, TEXT("a cor some, o céu escurece e a câmera se afasta"));
		Arena.Near(Hero.GetFeet().Z, Rules.Height, 10.0, TEXT("ele levita sobre o chão, mesmo tendo pulado"));
		Hero.PressJump();
		Hero.PressDash();
		Hero.Combat().PressAttack();
		Arena.Run(0.5);
		Arena.Check(FVector::Dist2D(Hero.GetFeet(), Middle) < 5.0 && !Hero.Combat().IsBusy(), TEXT("e não obedece durante o especial"));
		Arena.Run(Rules.Fall - 1.5 - 0.15);
		double Out = 0.0;
		for (const AMindEnemy* Foe : Foes)
		{
			Out = FMath::Max(Out, FVector::Dist2D(Foe->GetFeet(), Middle));
		}
		Arena.Check(Out < 330.0, TEXT("o sol arrasta todos para o centro"), FString::Printf(TEXT("o mais longe a %.0f cm"), Out));
		Arena.Run(Rules.End - Rules.Fall + 0.2);

		int32 Least = MAX_int32;
		int32 Most = 0;
		for (const AMindEnemy* Foe : Foes)
		{
			int32 Damage = 0;
			for (const FMindHit& Hit : Arena.Hits)
			{
				Damage += Hit.Target == &Foe->GetTarget() && Hit.Attack != TEXT("gaiola") ? Hit.Damage : 0;
			}
			Least = FMath::Min(Least, Damage);
			Most = FMath::Max(Most, Damage);
		}
		const int32 Expected = Rules.RingDamage + 7 * Rules.PullTick + Rules.FinalDamage;
		Arena.Check(Least == Expected && Most == Expected, TEXT("um anel, sete puxões e o final em cada um"), FString::Printf(TEXT("de %d a %d, esperado %d"), Least, Most, Expected));
		const int32 Caged = Arena.Hits.FilterByPredicate([](const FMindHit& Hit) { return Hit.Attack == TEXT("gaiola"); }).Num();
		Arena.Check(Caged >= 6, TEXT("a gaiola lançada antes seguiu ferindo"), FString::FromInt(Caged));
		Arena.Check(Beats.FindRef(EMindEclipseBeat::Bell) == 3 && Beats.FindRef(EMindEclipseBeat::Ring) == 3 && Beats.FindRef(EMindEclipseBeat::Drag) == 1 && Beats.FindRef(EMindEclipseBeat::Fall) == 1 && Beats.FindRef(EMindEclipseBeat::Ended) == 1, TEXT("três sinos, três anéis, um puxão e um fim"));
		const auto IsClean = [&] { return !Hero.Combat().IsInSpecial() && !Hero.IsGhost() && Hero.GetMesh()->IsVisible() && Stage.Noir == 0.0 && Stage.Dusk == 0.0 && Stage.Cine == 0.0 && Stage.EnemyTime == 1.0; };
		Arena.Check(IsClean(), TEXT("tudo volta ao normal no fim"));
		Arena.Check(Hero.GetFeet().Z < 1.0 && Hero.Movement().IsMovingOnGround() && Hero.View.Equals(View, 0.01), TEXT("termina no chão, sem virar a câmera"), Hero.GetFeet().ToCompactString());
		Arena.Check(Hero.Combat().GetPoints() < 50.0, TEXT("o especial não se recarrega sozinho"), FString::SanitizeFloat(Hero.Combat().GetPoints()));

		// interrompido no meio, pelo menu ou pela troca de classe, não sobra nada
		for (const bool bClass : { false, true })
		{
			Arena.Reset(Middle);
			Hero.SetHeroClass(EMindHeroClass::Mage);
			Hero.Combat().AddPoints(1000.0);
			Hero.Combat().PressSkill(EMindSkill::Special);
			Arena.Run(1.5);
			if (bClass)
			{
				Hero.SetHeroClass(EMindHeroClass::Warrior);
			}
			else
			{
				Hero.Revive();
			}
			Arena.Step();
			Arena.Check(IsClean(), bClass ? TEXT("trocar de classe encerra o especial") : TEXT("recomeçar no meio do especial não deixa rastro"));
			Hero.PressJump();
			Arena.Run(0.2);
			Arena.Check(Hero.GetFeet().Z > 50.0, TEXT("e o herói volta a obedecer"));
		}
	}
	return true;
}

/** Os especiais usados no ar descem ao chão, e nunca para dentro do que houver embaixo (CORRECOES.md, nº 15). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindSpecialPlaceTest, "ProjetoMind.Mago.Pouso", MindGameTestFlags)
bool FMindSpecialPlaceTest::RunTest(const FString&)
{
	FMindArena Arena(*this, 60.0);
	AMindHero& Hero = *Arena.Hero;
	FRuins Ruins(Arena);
	int32 Uses = 0;
	int32 Inside = 0;
	int32 Hanging = 0;
	while (Uses < 1500)
	{
		const FVector Feet = Ruins.Pick(Ruins.Random.FRandRange(0.0, 500.0));
		if (!Ruins.Fits(Feet))
		{
			continue;
		}
		++Uses;
		Hero.MoveTo(Feet);
		const FVector Ground = Hero.FindGround();
		Inside += !Ruins.Fits(Ground);
		Hanging += !Ruins.IsHeld(Ground);
	}
	Arena.Check(Inside == 0 && Hanging == 0, TEXT("1500 lugares ao acaso: o corpo sempre acha onde pousar"), FString::Printf(TEXT("%d dentro do cenário, %d no ar"), Inside, Hanging));

	// rente a uma caixa baixa: o meio do corpo passa ao lado dela, o ombro não
	Arena.AddBox(FVector(0.0, 300.0, 0.0), FVector(200.0, 200.0, 60.0), TEXT("Praca"));
	for (const EMindHeroClass Class : { EMindHeroClass::Warrior, EMindHeroClass::Mage })
	{
		Arena.Reset(FVector(125.0, 300.0, 300.0));
		Hero.SetHeroClass(Class);
		Hero.Combat().AddPoints(1000.0);
		Hero.Combat().PressSkill(EMindSkill::Special);
		Inside = 0;
		const bool bEnded = Arena.RunUntil([&] { Inside += !Ruins.Fits(Hero.GetFeet()); return !Hero.Combat().IsInSpecial(); }, 9.0);
		Arena.Check(bEnded && Inside == 0, Class == EMindHeroClass::Mage ? TEXT("a Missa ao lado de uma caixa não entra nela") : TEXT("o Réquiem ao lado de uma caixa não entra nela"), FString::Printf(TEXT("%d quadros dentro"), Inside));
	}
	return true;
}

/** Nenhuma magia deixa luz, selo ou corpo aceso: nem no fim, nem interrompida. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindMageFxTest, "ProjetoMind.Mago.Efeitos", MindGameTestFlags)
bool FMindMageFxTest::RunTest(const FString&)
{
	// o que some sozinho, como o sangue no chão, já se foi muito antes disto; o resto está aceso para sempre
	constexpr double Forever = 120.0;
	FMindArena Arena(*this, 30.0, false);
	AMindHero& Hero = *Arena.Hero;
	UMindFx& Fx = *Arena.World().GetSubsystem<UMindFx>();
	Arena.World().GetSubsystem<UMindPresentation>()->Follow(Hero);
	UMindTarget& Target = AddStatue(Arena, FVector(0.0, -300.0, 0.0)).GetTarget();
	const auto Begin = [&](FName Focus)
	{
		Arena.Reset(StartFeet);
		Hero.Equip(Focus);
		Hero.Combat().AddPoints(1000.0);
		LookAt(Hero, Target.GetCenter());
	};
	const auto IsOver = [&] { return Hero.Mage().GetLive().IsEmpty() && !Hero.Combat().IsInSpecial() && !Hero.Combat().IsBusy(); };
	const auto CheckDark = [&](const FString& What)
	{
		Arena.Run(0.2);
		const int32 Left = Fx.CountActive(Forever);
		Arena.Check(Left == 0, What, FString::Printf(TEXT("%d peças acesas"), Left));
	};
	int32 Most = 0;
	for (const FName Focus : FocusIds)
	{
		const FString Name = Focus.ToString();
		for (const EMindSkill Skill : { EMindSkill::Launcher, EMindSkill::Spin, EMindSkill::Barrage, EMindSkill::Wave, EMindSkill::Special })
		{
			const FString Which = FString::Printf(TEXT("%s, botão %d: "), *Name, static_cast<int32>(Skill));
			Begin(Focus);
			Hero.Combat().PressSkill(Skill);
			Arena.Run(0.6);
			Arena.Check(Fx.CountActive() > 0, Which + TEXT("a magia aparece"));
			Most = FMath::Max(Most, Fx.CountActive(Forever));
			Arena.RunUntil(IsOver, 12.0);
			CheckDark(Which + TEXT("no fim não sobra nada aceso"));

			// recomeço, troca de foco ou de classe no meio dela
			Begin(Focus);
			Hero.Combat().PressSkill(Skill);
			Arena.Run(Skill == EMindSkill::Special ? 2.2 : 0.6);
			Skill == EMindSkill::Special ? Hero.SetHeroClass(EMindHeroClass::Warrior) : Hero.Revive();
			CheckDark(Which + TEXT("interrompida também não"));
			Hero.SetHeroClass(EMindHeroClass::Mage);
		}
		Begin(Focus);
		Hero.Combat().bTrigger = true;
		Arena.Run(1.0);
		Arena.Check(Fx.CountActive() > 0, Name + TEXT(": a magia de segurar aparece"));
		Hero.Combat().bTrigger = false;
		Arena.RunUntil(IsOver, 12.0);
		CheckDark(Name + TEXT(": e apaga quando se solta o botão"));

		Begin(Focus);
		for (int32 Click = 0; Click < 16; ++Click)
		{
			Hero.Combat().PressAttack();
			Arena.Run(0.15);
		}
		Arena.RunUntil(IsOver, 12.0);
		CheckDark(Name + TEXT(": o combo não deixa nada aceso"));
	}
	Arena.Check(Most > 4, TEXT("o teste enxerga as peças que esperam ser soltas"), FString::FromInt(Most));
	return true;
}

#endif
