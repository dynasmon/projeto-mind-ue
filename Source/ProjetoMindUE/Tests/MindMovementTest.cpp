#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemies/MindEnemy.h"
#include "EngineUtils.h"
#include "Horde/MindHorde.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

namespace
{
	double Speed(const FMindArena& Arena) { return Arena.Hero->GetVelocity().Size2D(); }
	EMindPlayerState State(const FMindArena& Arena) { return Arena.Hero->Movement().GetState(); }

	/** Corre para onde o direcional aponta. */
	void Hold(FMindArena& Arena, double Forward, double Right)
	{
		Arena.Hold(Forward, Right);
		Arena.Hero->Movement().bWishRun = true;
	}

	/** O mesmo valor em todas as taxas de quadros. */
	void CheckSame(FAutomationTestBase& Test, const TArray<double>& Values, double Tolerance, const TCHAR* What)
	{
		const double Spread = FMath::Max(Values) - FMath::Min(Values);
		const FString Text = FString::JoinBy(Values, TEXT(", "), [](double Value) { return FString::Printf(TEXT("%.2f"), Value); });
		if (Spread > Tolerance)
		{
			Test.AddError(FString::Printf(TEXT("%s muda com a taxa de quadros: %s"), What, *Text));
		}
		else
		{
			Test.AddInfo(FString::Printf(TEXT("%s, valores a 30, 60, 144 e 240 quadros por segundo: %s"), What, *Text));
		}
	}
}

/** test_movimento */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindWalkTest, "ProjetoMind.Movimento.Andar", MindGameTestFlags)
bool FMindWalkTest::RunTest(const FString&)
{
	TArray<double> Started, Braked;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		Arena.Reset(FVector(0.0, 1800.0, 0.0));
		const double From = Hero.GetFeet().Y;
		Arena.Hold(1.0);
		// meio segundo é um número inteiro de quadros em todas as taxas
		Arena.Run(0.5);
		Arena.Near(Speed(Arena), 540.0, 5.0, TEXT("anda a 5,4 m/s"));
		Arena.Check(Hero.GetVelocity().Y < -500.0, TEXT("para a frente é -Y com a câmera em -90"));
		Started.Add(From - Hero.GetFeet().Y);
		Arena.Run(0.1);

		Hero.Movement().bWishRun = true;
		Arena.Run(0.6);
		Arena.Near(Speed(Arena), 980.0, 10.0, TEXT("corre a 9,8 m/s"));
		Arena.Check(Hero.Movement().IsRunning(), TEXT("está correndo"));

		Hero.Movement().bWishCrouch = true;
		Arena.Run(0.7);
		Arena.Near(Speed(Arena), 290.0, 10.0, TEXT("agachar tem prioridade: 2,9 m/s"));
		Arena.Near(Hero.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 2.0, 115.0, 0.1, TEXT("a cápsula encolhe ao agachar"));
		Arena.Near(Hero.GetFeet().Z, 0.0, 0.5, TEXT("agachado, os pés continuam no chão"));

		Hero.Movement().bWishCrouch = false;
		Arena.Run(0.5);
		Arena.Near(Hero.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 2.0, 180.0, 0.1, TEXT("levanta ao soltar"));

		const double Brake = Hero.GetFeet().Y;
		Arena.Hold(0.0);
		Arena.Run(0.35);
		Arena.Near(Speed(Arena), 0.0, 5.0, TEXT("para em menos de 0,35 s"));
		Braked.Add(Brake - Hero.GetFeet().Y);

		Arena.Reset(FVector::ZeroVector, 180.0);
		Arena.Hold(1.0);
		Arena.Run(0.5);
		Arena.Check(Hero.GetVelocity().X < -500.0, TEXT("movimento relativo à câmera"), Hero.GetVelocity().ToString());
		Arena.Near(FMath::Abs(FMath::FindDeltaAngleDegrees(Hero.GetActorRotation().Yaw, 180.0)), 0.0, 3.0, TEXT("o corpo vira para onde anda"));

		// travar o agachar, e correr levanta
		Arena.Reset(FVector::ZeroVector, 180.0);
		Hero.Movement().ToggleCrouch();
		Arena.Run(0.3);
		Arena.Check(State(Arena) == EMindPlayerState::Crouch, TEXT("o agachar trava"));
		Hero.Movement().bWishRun = true;
		Arena.Hold(1.0);
		Arena.Run(0.3);
		Arena.Check(State(Arena) == EMindPlayerState::Ground, TEXT("correr levanta quem travou o agachar"));
	}
	CheckSame(*this, Started, 1.0, TEXT("distância da arrancada, em cm"));
	CheckSame(*this, Braked, 1.0, TEXT("distância da freada, em cm"));
	return true;
}

/** O corpo se inclina com a aceleração. No original, a 240 quadros por segundo ele quase não inclinava e tremia. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindLeanTest, "ProjetoMind.Movimento.Inclinacao", MindGameTestFlags)
bool FMindLeanTest::RunTest(const FString&)
{
	TArray<double> Ahead, Aside;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		// quanto a cabeça sai da vertical, em graus, nos eixos do corpo: X para a frente, Y para a direita
		const auto Lean = [&]
		{
			const FVector Up = Arena.Hero->GetMesh()->GetRelativeRotation().Quaternion().GetUpVector();
			return FVector2D(FMath::RadiansToDegrees(FMath::Asin(Up.X)), FMath::RadiansToDegrees(FMath::Asin(Up.Y)));
		};
		Arena.Reset(FVector(0.0, 1800.0, 0.0));
		Arena.Near(Lean().Size(), 0.0, 0.1, TEXT("parado, o corpo fica em pé"));
		Hold(Arena, 1.0, 0.0);
		double Front = 0.0;
		for (int32 Frame = 0; Frame < FMath::RoundToInt32(0.5 * Rate); ++Frame)
		{
			Arena.Step();
			Front = FMath::Max(Front, Lean().X);
		}
		Hold(Arena, 0.0, 1.0);
		double Side = 0.0, Last = Lean().Y, Way = 0.0;
		int32 Turns = 0;
		for (int32 Frame = 0; Frame < FMath::RoundToInt32(0.6 * Rate); ++Frame)
		{
			Arena.Step();
			const double Now = Lean().Y;
			Side = FMath::Max(Side, FMath::Abs(Now));
			if (FMath::Abs(Now - Last) > 0.001)
			{
				Turns += (Now - Last) * Way < 0.0;
				Way = Now - Last;
			}
			Last = Now;
		}
		Arena.Check(Front > 3.0, TEXT("arranca inclinado para a frente"), FString::SanitizeFloat(Front));
		Arena.Check(Side > 3.0, TEXT("inclina para o lado na troca de direção"), FString::SanitizeFloat(Side));
		Arena.Check(Turns <= 3, TEXT("inclina e volta sem tremer"), FString::FromInt(Turns));
		Ahead.Add(Front);
		Aside.Add(Side);
	}
	CheckSame(*this, Ahead, 0.5, TEXT("inclinação na arrancada, em graus"));
	CheckSame(*this, Aside, 0.5, TEXT("inclinação na troca de lado, em graus"));
	return true;
}

/** Um degrau de meio-fio não atrapalha o passo, e uma mureta segura. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindStepTest, "ProjetoMind.Movimento.Degrau", MindGameTestFlags)
bool FMindStepTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		Arena.AddBox(FVector(0.0, -500.0, 0.0), FVector(400.0, 400.0, 17.0), TEXT("Praca"));
		Arena.AddBox(FVector(-900.0, -500.0, 0.0), FVector(400.0, 400.0, 60.0), TEXT("Praca"));
		Arena.Reset(FVector::ZeroVector);
		Arena.Hero->Movement().bWishRun = true;
		Arena.Hold(1.0);
		double Slowest = UE_BIG_NUMBER;
		double Jolt = 0.0;
		double LastPelvis = Arena.Hero->GetMesh()->GetComponentLocation().Z;
		Arena.Run(0.3);
		for (int32 Index = FMath::RoundToInt32(0.25 * Rate); Index > 0; --Index)
		{
			Arena.Step();
			Slowest = FMath::Min(Slowest, Speed(Arena));
			const double Pelvis = Arena.Hero->GetMesh()->GetComponentLocation().Z;
			Jolt = FMath::Max(Jolt, FMath::Abs(Pelvis - LastPelvis) * Rate);
			LastPelvis = Pelvis;
		}
		Arena.Near(Arena.Hero->GetFeet().Z, 17.0, 0.5, TEXT("sobe o meio-fio de 17 cm"));
		Arena.Check(Slowest > 930.0, TEXT("sem perder velocidade"), FString::Printf(TEXT("%.0f cm/s"), Slowest));
		// o corpo sobe os 17 cm em alguns quadros: de uma vez, a 240 quadros por segundo seriam 4080 cm/s
		Arena.Check(Jolt < 17.0 * 30.0, TEXT("o corpo sobe sem tranco"), FString::Printf(TEXT("%.0f cm/s"), Jolt));

		Arena.Reset(FVector(-900.0, 0.0, 0.0));
		Arena.Hold(1.0);
		Arena.Run(1.2);
		Arena.Near(Arena.Hero->GetFeet().Z, 0.0, 0.5, TEXT("não sobe uma mureta de 60 cm"));
	}
	return true;
}

/** O corpo de um inimigo, mesmo escondido à espera da vez, não é chão: só o cenário ergue os pés. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindFeetTest, "ProjetoMind.Movimento.Pes", MindGameTestFlags)
bool FMindFeetTest::RunTest(const FString&)
{
	FMindArena Arena(*this, 60.0, false);
	const auto Lowest = [&]
	{
		const USkeletalMeshComponent& Body = *Arena.Hero->GetMesh();
		return FMath::Min(Body.GetSocketLocation(TEXT("foot_l")).Z, Body.GetSocketLocation(TEXT("foot_r")).Z);
	};
	Arena.Run(1.0);
	const double Before = Lowest();
	UMindHorde::Get(Arena.World()).Prepare();
	int32 Count = 0;
	for (AMindEnemy* Body : TActorRange<AMindEnemy>(&Arena.World()))
	{
		Body->PlaceAt(Arena.Hero->GetFeet(), 0.0);
		++Count;
	}
	Arena.Run(1.0);
	Arena.Check(Count > 0, TEXT("há inimigos guardados"));
	Arena.Near(Lowest(), Before, 2.0, TEXT("os pés ficam no chão com um inimigo guardado no mesmo lugar"));
	return true;
}

/** test_pulo */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindJumpTest, "ProjetoMind.Movimento.Pulo", MindGameTestFlags)
bool FMindJumpTest::RunTest(const FString&)
{
	TArray<double> Heights, Doubles;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		const auto Grounded = [&] { return Hero.Movement().IsMovingOnGround(); };
		const auto Peak = [&](double Seconds)
		{
			double Top = 0.0;
			for (int32 Left = FMath::RoundToInt32(Seconds * Rate); Left > 0; --Left)
			{
				Arena.Step();
				Top = FMath::Max(Top, Hero.GetFeet().Z);
			}
			return Top;
		};

		double Impact = 0.0;
		Hero.OnLanded.AddLambda([&](double Value) { Impact = Value; });
		Hero.PressJump();
		Arena.Step();
		Arena.Check(!Grounded(), TEXT("sai do chão no mesmo quadro"));
		double Air = 1.0 / Rate;
		double Top = Hero.GetFeet().Z;
		while (!Grounded() && Air < 2.0)
		{
			Arena.Step();
			Top = FMath::Max(Top, Hero.GetFeet().Z);
			Air += 1.0 / Rate;
		}
		Heights.Add(Top);
		Arena.Near(Top, 192.4, 1.0, TEXT("altura do pulo"));
		Arena.Near(Air, 2.0 * 981.0 / 2500.0, 0.04, TEXT("tempo no ar"));
		Arena.Near(Impact, 981.0, 90.0, TEXT("velocidade do impacto"));

		Arena.Reset();
		Hero.PressJump();
		Arena.Run(0.32);
		Hero.PressJump();
		Arena.Step();
		Arena.Check(Hero.GetVelocity().Z > 900.0, TEXT("pulo duplo"), Hero.GetVelocity().ToString());
		Doubles.Add(Peak(0.6));
		Hero.PressJump();
		Arena.Step();
		Arena.Check(Hero.GetVelocity().Z < 500.0, TEXT("sem terceiro pulo"), Hero.GetVelocity().ToString());
		Arena.Run(1.4);
		Arena.Check(Grounded(), TEXT("volta ao chão"));

		// guardado: apertar pouco antes de tocar o chão
		Arena.Reset();
		Hero.PressJump();
		Arena.Run(0.70);
		Hero.Movement().AirJumps = 0;
		Hero.PressJump();
		Arena.Run(0.12);
		Arena.Check(Hero.GetVelocity().Z > 300.0, TEXT("pulo guardado antes de tocar o chão"), Hero.GetVelocity().ToString());

		// tolerância: ainda dá para pular logo depois da beirada
		Arena.AddBox(FVector(0.0, 2000.0, 0.0), FVector(400.0, 400.0, 300.0), TEXT("Praca"));
		for (const auto& [Wait, bJumps] : TArray<TPair<double, bool>>{ { 0.05, true }, { 0.20, false } })
		{
			Arena.Reset(FVector(0.0, 1850.0, 300.0));
			Arena.Hold(1.0);
			Arena.RunUntil([&] { return !Grounded(); }, 1.0);
			for (int32 Left = FMath::FloorToInt32(Wait * Rate); Left > 0; --Left)
			{
				Arena.Step();
			}
			Hero.Movement().AirJumps = 0;
			Hero.PressJump();
			Arena.Step();
			Arena.Check((Hero.GetVelocity().Z > 800.0) == bJumps, FString::Printf(TEXT("pulo %.2f s depois da beirada"), Wait), Hero.GetVelocity().ToString());
		}

		// pulo duplo com direção não perde embalo
		Arena.Reset(FVector(0.0, -2500.0, 0.0));
		Hero.PressJump();
		Arena.Run(0.1);
		Arena.Hold(1.0);
		Hero.PressJump();
		Arena.Step();
		// sai a 7,8 m/s e já no primeiro quadro começa a voltar para a velocidade de andar
		Arena.Check(Speed(Arena) > 715.0, TEXT("embalo do pulo duplo"), FString::SanitizeFloat(Speed(Arena)));
	}
	CheckSame(*this, Heights, 1.0, TEXT("altura do pulo, em cm"));
	return true;
}

/** test_esquiva */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindDashTest, "ProjetoMind.Movimento.Esquiva", MindGameTestFlags)
bool FMindDashTest::RunTest(const FString&)
{
	TArray<double> Distances, WithRun;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		const FVector From = Hero.GetFeet();
		Hero.PressDash();
		Arena.Check(State(Arena) == EMindPlayerState::Dash, TEXT("a esquiva começa na hora"));
		Arena.Run(0.16);
		Arena.Near(Speed(Arena), 2200.0, 10.0, TEXT("velocidade da esquiva"));
		Arena.Run(0.2);
		Arena.Check(State(Arena) == EMindPlayerState::Ground, TEXT("a esquiva termina"));
		Distances.Add(FVector::Dist2D(From, Hero.GetFeet()));
		Arena.Near(Distances.Last(), 513.3, 3.0, TEXT("distância da esquiva"));
		Hero.PressDash();
		Arena.Check(State(Arena) != EMindPlayerState::Dash, TEXT("respeita a recarga"));
		Arena.Run(0.2);
		Hero.PressDash();
		Arena.Check(State(Arena) == EMindPlayerState::Dash, TEXT("sai de novo depois da recarga"));

		// com direção, emenda na corrida
		Arena.Reset();
		const FVector Start = Hero.GetFeet();
		Arena.Hold(0.0, 1.0);
		Hero.Movement().bWishRun = true;
		Hero.PressDash();
		Arena.Run(0.5);
		WithRun.Add(FVector::Dist2D(Start, Hero.GetFeet()));
		Arena.Near(Speed(Arena), 980.0, 10.0, TEXT("a esquiva emenda na corrida"));
		Arena.Check(Hero.GetFeet().X - Start.X > 600.0, TEXT("a esquiva segue a direção pedida"), Hero.GetFeet().ToString());

		// no ar não perde altura
		Arena.Reset();
		Hero.PressJump();
		Arena.Run(0.3);
		const double Height = Hero.GetFeet().Z;
		Hero.PressDash();
		Arena.Run(0.2);
		Arena.Near(Hero.GetFeet().Z, Height, 0.5, TEXT("a esquiva no ar não cai"));

		// protege durante e um instante depois; passada a proteção, o golpe entra
		Arena.Reset();
		const double Hp = Hero.GetHp();
		int32 Evaded = 0;
		Hero.OnEvaded.AddLambda([&](const FVector&) { ++Evaded; });
		Hero.PressDash();
		Arena.Run(0.1);
		Arena.Check(!Hero.TakeHit(10.0, EMindHitKind::Normal, FVector(200.0, 0.0, 0.0), 200.0), TEXT("a esquiva anula o golpe"));
		Arena.Check(!Hero.TakeHit(10.0, EMindHitKind::Normal, FVector(200.0, 0.0, 0.0), 200.0) && Evaded == 1, TEXT("avisa uma vez por esquiva"), FString::FromInt(Evaded));
		Arena.Run(0.2);
		Arena.Check(State(Arena) != EMindPlayerState::Dash && !Hero.TakeHit(10.0, EMindHitKind::Normal, FVector(200.0, 0.0, 0.0), 200.0), TEXT("protege por mais um instante"));
		Arena.Run(0.2);
		Arena.Check(Hero.TakeHit(10.0, EMindHitKind::Normal, FVector(200.0, 0.0, 0.0), 200.0) && Hero.GetHp() == Hp - 10.0, TEXT("passada a proteção, o golpe entra"));
	}
	CheckSame(*this, Distances, 1.0, TEXT("distância da esquiva, em cm"));
	CheckSame(*this, WithRun, 1.0, TEXT("esquiva mais corrida, em cm"));
	return true;
}

/** test_parede */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindWallTest, "ProjetoMind.Movimento.Parede", MindGameTestFlags)
bool FMindWallTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		const auto Latched = [&] { return Hero.Movement().IsLatched(); };
		const auto Upright = [&](const FString& What)
		{
			const bool bGot = Arena.RunUntil(Latched, 1.5);
			Arena.Run(0.25);
			const auto Bone = [&](const TCHAR* Name) { return Hero.GetMesh()->GetBoneLocation(Name); };
			const double Up = (Bone(TEXT("neck_01")) - Bone(TEXT("pelvis"))).GetSafeNormal().Z;
			Arena.Check(bGot && Up > 0.85 && Bone(TEXT("neck_01")).Z - Bone(TEXT("foot_l")).Z > 60.0, TEXT("na parede em pé: ") + What, FString::Printf(TEXT("agarrou %d, tronco %.2f"), bGot, Up));
		};

		Arena.Reset(FVector(FMindArena::WallX - 80.0, 0.0, 0.0), 0.0);
		Arena.Hold(1.0);
		Hero.PressJump();
		Arena.Check(Arena.RunUntil(Latched, 1.0), TEXT("agarra a parede"), Hero.GetFeet().ToString());
		Arena.Hold(0.0);
		Arena.Near(FMindArena::WallX - Hero.GetFeet().X, 40.0, 1.0, TEXT("distância da parede"));
		const double From = Hero.GetFeet().Z;
		Arena.Run(0.6);
		Arena.Near(From - Hero.GetFeet().Z, 35.0 * 0.6, 2.0, TEXT("desliza a 0,35 m/s"));
		Arena.Check(Latched(), TEXT("segura a parede"));
		Hero.PressJump();
		Arena.Step();
		Arena.Check(Hero.GetVelocity().X < -800.0 && Hero.GetVelocity().Z > 900.0, TEXT("salto de parede"), Hero.GetVelocity().ToString());
		Arena.Run(1.5);

		// chegar no meio do mortal do pulo duplo não pode deixar o corpo de cabeça para baixo
		struct FCase { const TCHAR* Name; double Gap; double Wait; };
		for (const FCase& Case : { FCase{ TEXT("pulo simples"), 80.0, 0.0 }, FCase{ TEXT("mortal no começo"), 260.0, 0.17 }, FCase{ TEXT("mortal no meio"), 360.0, 0.23 }, FCase{ TEXT("mortal no fim"), 460.0, 0.30 } })
		{
			Arena.Reset(FVector(FMindArena::WallX - Case.Gap, 0.0, 0.0), 0.0);
			Arena.Hold(1.0);
			Hero.PressJump();
			if (Case.Wait > 0.0)
			{
				Arena.Run(Case.Wait);
				Hero.PressJump();
			}
			Upright(Case.Name);
		}

		// solta com o tempo, com agachar e andando para longe
		Arena.Run(2.6);
		Arena.Check(!Latched(), TEXT("solta a parede depois de 2,6 s"));
		Arena.Reset(FVector(FMindArena::WallX - 80.0, 0.0, 0.0), 0.0);
		Arena.Hold(1.0);
		Hero.PressJump();
		Arena.RunUntil(Latched, 1.0);
		Arena.Hold(-1.0);
		Arena.Run(0.1);
		Arena.Check(!Latched(), TEXT("solta ao andar para longe"));

		// quem morre não se segura
		Arena.Reset(FVector(FMindArena::WallX - 80.0, 0.0, 0.0), 0.0);
		Arena.Hold(1.0);
		Hero.PressJump();
		Arena.RunUntil(Latched, 1.0);
		Hero.TakeHit(9999.0, EMindHitKind::Normal, FVector::ZeroVector, 0.0);
		Arena.Run(1.5);
		Arena.Check(!Hero.IsAlive() && Hero.Movement().IsMovingOnGround(), TEXT("quem morre na parede cai"), Hero.GetFeet().ToString());
	}
	return true;
}

#endif
