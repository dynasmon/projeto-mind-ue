#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindUnits.h"
#include "Import/MindJson.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationSystem.h"
#include "Tests/MindPlaza.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags MindNavigationFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** A malha original arredonda a altura para cima, em células de 25 cm: o chão em 0 e 16 cm aparece em 50, e o adro, de 80 cm, em 125. */
	constexpr double OriginalLift = 42.0;

	FVector ToPoint(const TSharedPtr<FJsonValue>& Json)
	{
		const TArray<TSharedPtr<FJsonValue>>& Values = Json->AsArray();
		return MindUnits::Position(FVector(Values[0]->AsNumber(), Values[1]->AsNumber(), Values[2]->AsNumber()));
	}

	/** Chão andável visto por uma grade de pontos: em cada ponto, as alturas em que dá para pisar. */
	class FWalkable
	{
	public:
		/** Uma célula da malha original. */
		static constexpr double Step = 25.0;

		explicit FWalkable(const FBox& Limits) : Origin(Limits.Min), Size(FMath::CeilToInt32(Limits.GetSize().X / Step) + 1, FMath::CeilToInt32(Limits.GetSize().Y / Step) + 1) { Heights.SetNum(Size.X * Size.Y); }

		void Add(TConstArrayView<FVector> Corners)
		{
			for (int32 Index = 1; Index + 1 < Corners.Num(); ++Index)
			{
				Triangle(Corners[0], Corners[Index], Corners[Index + 1]);
			}
		}

		/** A nossa malha: em cada ponto, as alturas do chão detalhado. */
		void Add(const ARecastNavMesh& Mesh, const FBox& Limits)
		{
			for (int32 Index = 0; Index < Heights.Num(); ++Index)
			{
				TArray<FNavLocation> Floors;
				Mesh.ProjectPointMulti(FVector(Origin.X + Index % Size.X * Step, Origin.Y + Index / Size.X * Step, 0.0), Floors, FVector(1.0, 1.0, 0.0), Limits.Min.Z, Limits.Max.Z);
				for (const FNavLocation& Floor : Floors)
				{
					AddHeight(Heights[Index], Floor.Location.Z);
				}
			}
		}

		/** Deixa esta parte da praça fora da comparação. */
		void Forget(const FBox2D& Part)
		{
			for (int32 Index = 0; Index < Heights.Num(); ++Index)
			{
				if (Part.IsInside(FVector2D(Origin.X + Index % Size.X * Step, Origin.Y + Index / Size.X * Step)))
				{
					Heights[Index].Reset();
				}
			}
		}

		/** Dos pontos daqui, a parte que também é chão em `Other`, com esta folga em células para os lados. */
		double Agreement(const FWalkable& Other, int32 Slack) const
		{
			int32 Total = 0, Found = 0;
			for (int32 Y = 0; Y < Size.Y; ++Y)
			{
				for (int32 X = 0; X < Size.X; ++X)
				{
					for (const double Height : Heights[Y * Size.X + X])
					{
						++Total;
						Found += Other.Has(X, Y, Height, Slack);
					}
				}
			}
			return double(Found) / FMath::Max(1, Total);
		}

		/** Os lugares com mais pontos que não estão em `Other`, em metros, para achar a causa de uma diferença. */
		FString Missing(const FWalkable& Other, int32 Slack) const
		{
			TMap<FString, int32> Places;
			for (int32 Index = 0; Index < Heights.Num(); ++Index)
			{
				for (const double Height : Heights[Index])
				{
					if (!Other.Has(Index % Size.X, Index / Size.X, Height, Slack))
					{
						const FVector Place = (Origin + FVector(Index % Size.X * Step, Index / Size.X * Step, 0.0)) / MindUnits::CmPerMeter;
						++Places.FindOrAdd(FString::Printf(TEXT("(%.0f, %.0f, %.1f)"), Place.X, Place.Y, Height / MindUnits::CmPerMeter));
					}
				}
			}
			Places.ValueSort(TGreater<int32>());
			TArray<FString> Names;
			Places.GetKeys(Names);
			Names.SetNum(FMath::Min(Names.Num(), 5));
			return FString::Join(Names, TEXT(", "));
		}

		/** Metros quadrados, vistos de cima. */
		double Area() const
		{
			int32 Total = 0;
			for (const TArray<double>& Floors : Heights)
			{
				Total += Floors.Num();
			}
			return Total * FMath::Square(Step / MindUnits::CmPerMeter);
		}

	private:
		bool Has(int32 X, int32 Y, double Height, int32 Slack) const
		{
			constexpr double HeightSlack = 25.0;
			for (int32 Row = FMath::Max(0, Y - Slack); Row <= FMath::Min(Size.Y - 1, Y + Slack); ++Row)
			{
				for (int32 Column = FMath::Max(0, X - Slack); Column <= FMath::Min(Size.X - 1, X + Slack); ++Column)
				{
					if (Heights[Row * Size.X + Column].ContainsByPredicate([Height](double Other) { return FMath::Abs(Other - Height) <= HeightSlack; }))
					{
						return true;
					}
				}
			}
			return false;
		}

		/** Um ponto na divisa de dois polígonos é o mesmo chão. */
		static void AddHeight(TArray<double>& Floors, double Height)
		{
			if (!Floors.ContainsByPredicate([Height](double Other) { return FMath::Abs(Other - Height) < 10.0; }))
			{
				Floors.Add(Height);
			}
		}

		void Triangle(const FVector& A, const FVector& B, const FVector& C)
		{
			const double Twice = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
			if (FMath::IsNearlyZero(Twice))
			{
				return;
			}
			const FBox Box({ A, B, C });
			for (int32 Y = FMath::Max(0, FMath::CeilToInt32((Box.Min.Y - Origin.Y) / Step)); Y <= FMath::Min(Size.Y - 1, FMath::FloorToInt32((Box.Max.Y - Origin.Y) / Step)); ++Y)
			{
				for (int32 X = FMath::Max(0, FMath::CeilToInt32((Box.Min.X - Origin.X) / Step)); X <= FMath::Min(Size.X - 1, FMath::FloorToInt32((Box.Max.X - Origin.X) / Step)); ++X)
				{
					const FVector2D Point(Origin.X + X * Step, Origin.Y + Y * Step);
					const double V = ((Point.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (Point.Y - A.Y)) / Twice;
					const double W = ((B.X - A.X) * (Point.Y - A.Y) - (Point.X - A.X) * (B.Y - A.Y)) / Twice;
					if (V >= -1e-6 && W >= -1e-6 && V + W <= 1.0 + 1e-6)
					{
						AddHeight(Heights[Y * Size.X + X], A.Z + V * (B.Z - A.Z) + W * (C.Z - A.Z));
					}
				}
			}
		}

		FVector Origin;
		FIntPoint Size;
		TArray<TArray<double>> Heights;
	};
}

/** Onde os inimigos podem andar, contra a malha de navegação do original, e caminho completo de cada nascedouro até o jogador. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPlazaNavigationTest, "ProjetoMind.Praca.Navegacao", MindNavigationFlags)
bool FMindPlazaNavigationTest::RunTest(const FString&)
{
	UWorld* World = MindPlaza::Open(*this);
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const ARecastNavMesh* Mesh = Navigation ? Cast<ARecastNavMesh>(Navigation->GetDefaultNavDataInstance()) : nullptr;
	const TSharedPtr<FJsonObject> Json = FMindJson::Load(TEXT("navegacao.json"));
	if (!TestNotNull(TEXT("malha de navegação gravada no nível"), Mesh) || !TestTrue(TEXT("navegacao.json"), Json.IsValid()))
	{
		return false;
	}

	const TSharedPtr<FJsonObject> Agent = Json->GetObjectField(TEXT("agente"));
	TestEqual(TEXT("raio"), double(Mesh->AgentRadius), Agent->GetNumberField(TEXT("raio_m")) * MindUnits::CmPerMeter, 0.01);
	TestEqual(TEXT("altura"), double(Mesh->AgentHeight), Agent->GetNumberField(TEXT("altura_m")) * MindUnits::CmPerMeter, 0.01);
	TestEqual(TEXT("rampa"), double(Mesh->AgentMaxSlope), Agent->GetNumberField(TEXT("rampa_graus")), 0.01);
	for (const ENavigationDataResolution Resolution : { ENavigationDataResolution::Low, ENavigationDataResolution::Default, ENavigationDataResolution::High })
	{
		TestEqual(TEXT("degrau"), double(Mesh->GetAgentMaxStepHeight(Resolution)), Agent->GetNumberField(TEXT("degrau_m")) * MindUnits::CmPerMeter, 0.01);
	}
	TestTrue(TEXT("células iguais ou mais finas que as do original"), Mesh->GetCellSize(ENavigationDataResolution::Default) <= Json->GetNumberField(TEXT("celula_m")) * MindUnits::CmPerMeter);

	const TSharedPtr<FJsonObject> Limits = Json->GetObjectField(TEXT("limites_m"));
	// a Godot não deixa o inimigo encostar nos limites: recua o raio dele para dentro
	const double Radius = Agent->GetNumberField(TEXT("raio_m")) * MindUnits::CmPerMeter;
	const FBox Expected = FBox(ToPoint(Limits->TryGetField(TEXT("menor"))), ToPoint(Limits->TryGetField(TEXT("maior")))).ExpandBy(FVector(-Radius, -Radius, 0.0));
	TArray<FString> Errors;
	const AActor* Volume = MindPlaza::Actors(World, Errors).FindRef(TEXT("Ambiente/Navegacao"));
	const FBox Actual = Volume ? Volume->GetComponentsBoundingBox(true).ExpandBy(0.1) : FBox(ForceInit);
	// a nossa vai mais longe, até o fundo dos becos: quem se esconde lá não pode ficar a salvo
	TestTrue(FString::Printf(TEXT("limites: %s, com os do original dentro: %s"), *Actual.ToString(), *Expected.ToString()), Actual.IsInsideOrOn(Expected.Min) && Actual.IsInsideOrOn(Expected.Max));
	for (const double Side : { -1.0, 1.0 })
	{
		for (const FVector& Deep : { FVector(Side * 2040.0, -750.0, 0.0), FVector(Side * 2040.0, 750.0, 0.0), FVector(Side * 1720.0, -2420.0, 16.0) })
		{
			FNavLocation There;
			TestTrue(Deep.ToCompactString() + TEXT(" em chão andável"), Mesh->ProjectPoint(Deep, There, FVector(40.0, 40.0, 100.0)));
		}
	}

	FWalkable Original(Expected), Shifted(Expected), Ours(Expected);
	for (const TSharedPtr<FJsonValue>& Polygon : Json->GetArrayField(TEXT("poligonos")))
	{
		TArray<FVector> Corners;
		for (const TSharedPtr<FJsonValue>& Corner : Polygon->AsArray())
		{
			Corners.Add(ToPoint(Corner) - FVector(0.0, 0.0, OriginalLift));
		}
		Original.Add(Corners);
		for (FVector& Corner : Corners)
		{
			Corner.X += MindUnits::CmPerMeter;
		}
		Shifted.Add(Corners);
	}
	Ours.Add(*Mesh, Expected);
	// os lados da escadaria têm outra forma aqui, a que se vê: quem está na calçada sobe por eles
	const auto ForgetSides = [](FWalkable& Floor)
	{
		for (const double Side : { -1.0, 1.0 })
		{
			const FVector2D Corner(Side * 1350.0, -1870.0);
			Floor.Forget(FBox2D(Corner - FVector2D(300.0, 190.0), Corner + FVector2D(300.0, 190.0)));
		}
	};
	ForgetSides(Original);
	ForgetSides(Shifted);
	ForgetSides(Ours);
	for (const double Side : { -1.0, 1.0 })
	{
		FNavLocation Foot, Top;
		const bool bBoth = Mesh->ProjectPoint(FVector(Side * 1590.0, -1930.0, 16.0), Foot, FVector(30.0, 30.0, 60.0)) && Mesh->ProjectPoint(FVector(Side * 1290.0, -1930.0, 40.0), Top, FVector(30.0, 30.0, 60.0));
		const FPathFindingResult Up = bBoth ? Navigation->FindPathSync(FPathFindingQuery(nullptr, *Mesh, Foot.Location, Top.Location)) : FPathFindingResult();
		TestTrue(TEXT("da calçada se sobe direto pelo lado da escadaria"), Up.IsSuccessful() && !Up.IsPartial() && Up.Path->GetLength() < 450.0);
	}
	const double Lost = 1.0 - Original.Agreement(Ours, 1), Extra = 1.0 - Ours.Agreement(Original, 1);
	TestTrue(FString::Printf(TEXT("%.2f%% do chão original não é andável aqui: %s"), 100.0 * Lost, *Original.Missing(Ours, 1)), Lost < 0.005);
	TestTrue(FString::Printf(TEXT("%.2f%% do chão andável não é do original: %s"), 100.0 * Extra, *Ours.Missing(Original, 1)), Extra < 0.005);
	TestEqual(TEXT("área andável"), Ours.Area() / Original.Area(), 1.0, 0.02);
	// contraprova: a mesma malha, um metro para o lado, tem de ser reprovada
	TestTrue(TEXT("percebe a malha fora do lugar"), Shifted.Agreement(Ours, 1) < 0.98);
	AddInfo(FString::Printf(TEXT("%.0f m² andáveis, %.0f no original; valores iguais em %.1f%% dos pontos e em %.1f%% com folga de 25 cm"), Ours.Area(), Original.Area(), 100.0 * Original.Agreement(Ours, 0), 100.0 * (1.0 - Lost)));

	// da horda e dos bonecos até o jogador
	const auto Ground = [&](const FVector& Point, FNavLocation& Result) { return Mesh->ProjectPoint(Point, Result, FVector(10.0, 10.0, 100.0)); };
	TMap<FString, FVector> Starts;
	FVector Player = FVector::ZeroVector;
	const TSharedPtr<FJsonObject> Plaza = FMindJson::Load(TEXT("praca.json"));
	for (const TSharedPtr<FJsonValue>& Object : Plaza->GetArrayField(TEXT("objetos")))
	{
		const TSharedPtr<FJsonObject> Data = Object->AsObject();
		if (Data->GetStringField(TEXT("tipo")) == TEXT("Marker3D"))
		{
			const FString Key = Data->GetStringField(TEXT("nome"));
			const FVector Point = ToPoint(Data->GetObjectField(TEXT("godot"))->TryGetField(TEXT("pos")));
			(Key == TEXT("Marcadores/InicioJogador") ? Player : Starts.Add(Key)) = Point;
		}
	}
	const TSharedPtr<FJsonObject> Horde = FMindJson::Load(TEXT("constantes.json"))->GetObjectField(TEXT("scripts/horde/horde.gd"));
	for (const TSharedPtr<FJsonValue>& Gate : Horde->GetArrayField(TEXT("GATES")))
	{
		Starts.Add(FString::Printf(TEXT("portão %d da horda"), Starts.Num()), ToPoint(Gate->AsArray()[0]));
	}
	TestEqual(TEXT("bonecos e portões"), Starts.Num(), 8);
	FNavLocation End;
	TestTrue(TEXT("o jogador começa em chão andável"), Ground(Player, End));
	for (const TPair<FString, FVector>& Start : Starts)
	{
		FNavLocation From;
		if (TestTrue(Start.Key + TEXT(" em chão andável"), Ground(Start.Value, From)))
		{
			const FPathFindingResult Path = Navigation->FindPathSync(FPathFindingQuery(nullptr, *Mesh, From.Location, End.Location));
			TestTrue(Start.Key + TEXT(" chega até o jogador"), Path.IsSuccessful() && !Path.IsPartial());
		}
	}

	// os orks têm a própria malha, que passa mais longe das paredes
	const UMindEnemyData& Chief = MindData::Enemy(TEXT("ork_chefe"));
	const ARecastNavMesh* Wide = Cast<ARecastNavMesh>(Navigation->GetNavDataForProps(FNavAgentProperties(Chief.Radius * 0.85f, 200.0f)));
	if (!TestTrue(TEXT("malha própria dos orks"), Wide && Wide != Mesh) || !TestTrue(TEXT("o chefe cabe na malha dos orks"), Wide->AgentRadius >= Chief.Radius * 0.85f))
	{
		return false;
	}
	FWalkable Broad(Expected);
	Broad.Add(*Wide, Expected);
	ForgetSides(Broad);
	TestTrue(TEXT("a malha dos orks fica dentro da dos goblins"), Broad.Agreement(Ours, 1) > 0.995 && Broad.Area() < Ours.Area());
	FNavLocation Goal;
	TestTrue(TEXT("o jogador começa onde um ork pode chegar"), Wide->ProjectPoint(Player, Goal, FVector(10.0, 10.0, 100.0)));
	for (const TPair<FString, FVector>& Start : Starts)
	{
		FNavLocation From;
		if (Start.Key.StartsWith(TEXT("portão")) && TestTrue(Start.Key + TEXT(": um ork cabe na saída"), Wide->ProjectPoint(Start.Value, From, FVector(100.0, 100.0, 100.0))))
		{
			const FPathFindingResult Path = Navigation->FindPathSync(FPathFindingQuery(nullptr, *Wide, From.Location, Goal.Location));
			TestTrue(Start.Key + TEXT(": um ork chega até o jogador"), Path.IsSuccessful() && !Path.IsPartial());
		}
	}
	AddInfo(FString::Printf(TEXT("%.0f m² andáveis para os orks"), Broad.Area()));
	return true;
}

#endif
