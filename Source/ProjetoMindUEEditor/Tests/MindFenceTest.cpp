#include "Engine/World.h"
#include "Tests/MindPlaza.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags MindFenceFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Onde a praça termina, por trás dos prédios e das torres. */
	const FBox2D Rim(FVector2D(-2500.0, -3005.0), FVector2D(2500.0, 2800.0));

	/** Uma camada da praça, vista por uma grade: por onde passa um corpo menor que o herói agachado. */
	class FLayer
	{
	public:
		static constexpr double Step = 40.0;
		static constexpr int32 Half = 90;
		static constexpr int32 Side = Half * 2 + 1;

		FLayer(const UWorld& InWorld, double InHeight) : World(InWorld), Height(InHeight), Reached(false, Side * Side)
		{
			TArray<FIntPoint> Queue = { FIntPoint(Half, Half + 8) };
			Reached[Queue[0].Y * Side + Queue[0].X] = true;
			while (!Queue.IsEmpty())
			{
				const FIntPoint From = Queue.Pop(EAllowShrinking::No);
				for (const FIntPoint Way : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) })
				{
					const FIntPoint To = From + Way;
					if (To.X < 0 || To.Y < 0 || To.X >= Side || To.Y >= Side || Reached[To.Y * Side + To.X] || World.SweepTestByChannel(Place(From), Place(To), FQuat::Identity, ECC_Pawn, Body))
					{
						continue;
					}
					Reached[To.Y * Side + To.X] = true;
					Queue.Add(To);
					if (!Rim.IsInside(FVector2D(Place(To))))
					{
						Exit = Place(To);
						return;
					}
				}
			}
			// buracos: cabe alguém, mas nesta altura não se chega andando nem se sai
			for (int32 Cell = 0; Cell < Side * Side; ++Cell)
			{
				const FVector At = Place(FIntPoint(Cell % Side, Cell / Side));
				if (!Reached[Cell] && Rim.IsInside(FVector2D(At)) && !World.OverlapAnyTestByChannel(At, FQuat::Identity, ECC_Pawn, Body))
				{
					Holes.Add(At);
				}
			}
		}

		/** Os lugares a que se chega nesta altura. */
		TArray<FVector> Places() const
		{
			TArray<FVector> Result;
			for (TConstSetBitIterator<> Cell(Reached); Cell; ++Cell)
			{
				Result.Add(Place(FIntPoint(Cell.GetIndex() % Side, Cell.GetIndex() / Side)));
			}
			return Result;
		}

		/** Por onde se sai da praça, se houver por onde. */
		TOptional<FVector> Exit;
		TArray<FVector> Holes;

	private:
		FVector Place(FIntPoint Cell) const { return FVector((Cell.X - Half) * Step, (Cell.Y - Half) * Step, Height); }

		const FCollisionShape Body = FCollisionShape::MakeCapsule(30.0f, 45.0f);
		const UWorld& World;
		double Height;
		TBitArray<> Reached;
	};
}

/** Ninguém sai da praça, em altura nenhuma, nem cai num buraco de onde não se volta. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPlazaFenceTest, "ProjetoMind.Praca.Fechada", MindFenceFlags)
bool FMindPlazaFenceTest::RunTest(const FString&)
{
	const UWorld* World = MindPlaza::Open(*this);
	for (const double Height : { 130.0, 300.0, 600.0, 860.0, 1000.0, 1500.0, 2200.0, 2700.0, 3200.0, 4200.0, 5500.0 })
	{
		const FLayer Layer(*World, Height);
		TestFalse(FString::Printf(TEXT("a %.0f m do chão, dá para sair por %s"), Height / 100.0, Layer.Exit ? *Layer.Exit->ToCompactString() : TEXT("lugar nenhum")), Layer.Exit.IsSet());
		// rente ao chão há cantos atrás da caçamba e dos caixotes; deles se sai pulando
		TestEqual(FString::Printf(TEXT("a %.0f m do chão, pontos em buracos sem saída (o primeiro em %s)"), Height / 100.0, Layer.Holes.IsEmpty() ? TEXT("lugar nenhum") : *Layer.Holes[0].ToCompactString()), Height < 250.0 ? 0 : Layer.Holes.Num(), 0);
	}
	return true;
}

/** Onde se pisa há chão desenhado. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPlazaGroundTest, "ProjetoMind.Praca.Chao", MindFenceFlags)
bool FMindPlazaGroundTest::RunTest(const FString&)
{
	const UWorld* World = MindPlaza::Open(*this);
	TArray<FString> Errors;
	const AMindRain* Rain = Cast<AMindRain>(MindPlaza::Actors(World, Errors).FindRef(TEXT("Ambiente/Chuva")));
	if (!TestTrue(TEXT("há o mapa de alturas no nível"), Rain && Rain->Heights))
	{
		return false;
	}
	const MindPlaza::FHeights Heights(*Rain);
	// junto da guia e na beira da escadaria a rampa em que se pisa passa um pouco do que se vê
	constexpr double Slack = 25.0;
	// a quina da guia é redonda e a da colisão, viva: vale o chão mais alto a um palmo dali
	const auto Drawn = [&](const FVector& At)
	{
		double Best = Heights.At(At);
		for (const FVector& Near : { FVector(12.0, 0.0, 0.0), FVector(-12.0, 0.0, 0.0), FVector(0.0, 12.0, 0.0), FVector(0.0, -12.0, 0.0) })
		{
			Best = FMath::Max(Best, Heights.At(At + Near));
		}
		return Best;
	};
	int32 NumSteps = 0;
	TMap<FString, int32> Empty;
	for (const FVector& Place : FLayer(*World, 130.0).Places())
	{
		for (const FVector& Aside : { FVector(0.0, 0.0, 0.0), FVector(20.0, 0.0, 0.0), FVector(0.0, 20.0, 0.0), FVector(20.0, 20.0, 0.0) })
		{
			FHitResult Floor;
			const FVector From = Place + Aside;
			if (World->LineTraceSingleByChannel(Floor, From, From - FVector(0.0, 0.0, 200.0), ECC_Pawn) && !Floor.bStartPenetrating && Floor.ImpactPoint.Z < 40.0)
			{
				++NumSteps;
				if (Drawn(From) < Floor.ImpactPoint.Z - Slack)
				{
					++Empty.FindOrAdd(FString::Printf(TEXT("(%.0f, %.0f)"), From.X / 100.0, From.Y / 100.0));
				}
			}
		}
	}
	Empty.ValueSort(TGreater<int32>());
	TArray<FString> Names;
	Empty.GetKeys(Names);
	TestEqual(FString::Printf(TEXT("metros em que se pisa no vazio: %s"), *FString::Join(Names, TEXT(" "))), Names.Num(), 0);
	AddInfo(FString::Printf(TEXT("%d pontos pisados, com valores do mapa"), NumSteps));
	return TestTrue(TEXT("há onde pisar"), NumSteps > 5000);
}

/** Na escadaria se anda numa rampa, mas os pés e os corpos caídos ficam nos degraus que se veem. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPlazaStepsTest, "ProjetoMind.Praca.Degraus", MindFenceFlags)
bool FMindPlazaStepsTest::RunTest(const FString&)
{
	const UWorld* World = MindPlaza::Open(*this);
	TArray<FString> Errors;
	const AMindRain* Rain = Cast<AMindRain>(MindPlaza::Actors(World, Errors).FindRef(TEXT("Ambiente/Chuva")));
	if (!TestTrue(TEXT("há o mapa de alturas no nível"), Rain && Rain->Heights))
	{
		return false;
	}
	const MindPlaza::FHeights Heights(*Rain);
	const auto Floor = [World](const FVector& At, ECollisionChannel Channel, double Radius = 0.0)
	{
		FHitResult Hit;
		const FVector Down(0.0, 0.0, 150.0);
		World->SweepSingleByChannel(Hit, At + Down, At - Down, FQuat::Identity, Channel, FCollisionShape::MakeSphere(static_cast<float>(Radius)));
		return Hit.bBlockingHit ? Hit.ImpactPoint.Z : -1000.0;
	};
	double WorstFeet = 0.0;
	double WorstBody = 0.0;
	double Between = 0.0;
	double Highest = 0.0;
	int32 NumPlaces = 0;
	// do pé da escadaria ao adro, com os dois lados; antes dela há a base das estátuas e a quina redonda da guia
	for (double Y = -1785.0; Y > -2060.0; Y -= 5.0)
	{
		// ao lado do adro já é a base das torres
		const double Wide = Y > -2005.0 ? 1540.0 : 1360.0;
		for (double X = -Wide; X <= Wide; X += 20.0)
		{
			const FVector At(X, Y, 0.0);
			const double Seen = Heights.At(At);
			// na quina o mapa mistura os dois degraus
			if (FMath::Abs(Heights.At(At + FVector(0.0, 9.0, 0.0)) - Seen) > 1.0 || FMath::Abs(Heights.At(At - FVector(0.0, 9.0, 0.0)) - Seen) > 1.0 || Seen > 85.0)
			{
				continue;
			}
			++NumPlaces;
			Highest = FMath::Max(Highest, Seen);
			WorstFeet = FMath::Max(WorstFeet, FMath::Abs(Floor(At, ECC_WorldStatic) - Seen));
			WorstBody = FMath::Max(WorstBody, FMath::Abs(Floor(At, ECC_PhysicsBody) - Seen));
			Between = FMath::Max(Between, FMath::Abs(Floor(At, ECC_Pawn) - Seen));
		}
	}
	AddInfo(FString::Printf(TEXT("%d valores do mapa até %.0f cm: os pés erram no máximo %.1f cm, os corpos %.1f cm; a rampa em que se anda, %.1f cm"), NumPlaces, Highest, WorstFeet, WorstBody, Between));
	TestTrue(TEXT("a escadaria inteira foi conferida"), NumPlaces > 4000 && Highest > 75.0);
	TestTrue(TEXT("os pés ficam no degrau que se vê"), WorstFeet < 2.5);
	TestTrue(TEXT("os corpos ficam no degrau que se vê"), WorstBody < 2.5);
	// a maior diferença é nos fundos do segundo degrau, ao lado da torre; no original eram 64 cm
	TestTrue(TEXT("quem anda continua numa rampa, rente aos degraus"), Between > 4.0 && Between < 20.0);
	return true;
}

#endif
