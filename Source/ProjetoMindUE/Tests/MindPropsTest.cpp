#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Player/MindHero.h"
#include "World/MindProps.h"

namespace
{
	/** Um cubo de `Side` cm com a marca de um adereço da praça. */
	UStaticMeshComponent& AddProp(FMindArena& Arena, const FVector& Base, double Side, const TCHAR* Mark)
	{
		AStaticMeshActor* Actor = Arena.World().SpawnActor<AStaticMeshActor>(Base + FVector(0.0, 0.0, Side / 2.0), FRotator::ZeroRotator);
		Actor->SetMobility(EComponentMobility::Movable);
		Actor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Actor->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("NoCollision"));
		Actor->SetActorScale3D(FVector(Side / 100.0));
		Actor->Tags.Add(Mark);
		return *Actor->GetStaticMeshComponent();
	}

	double TiltOf(const UStaticMeshComponent& Mesh) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Mesh.GetUpVector().Z, -1.0, 1.0))); }
}

/** Peça leve: fica quieta até alguém passar ou bater, não segura o herói, voa sem entrar no chão, para, e volta ao lugar na partida nova. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindLoosePropsTest, "ProjetoMind.Aderecos.Soltos", MindGameTestFlags)
bool FMindLoosePropsTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate, false);
		UMindProps& Props = UMindProps::Get(Arena.World());
		const auto Walk = [&]
		{
			Arena.Reset(FVector(0.0, 300.0, 0.0));
			Arena.Hold(1.0);
			Arena.Run(1.5);
			const FVector End = Arena.Hero->GetFeet();
			Arena.Hold(0.0);
			return End;
		};
		const FVector Free = Walk();

		UStaticMeshComponent& Bag = AddProp(Arena, FVector(0.0, 0.0, 0.0), 50.0, TEXT("solto"));
		Props.FindProps();
		const FVector Home = Bag.GetComponentLocation();
		Arena.Reset(FVector(0.0, 900.0, 0.0));
		Arena.Run(1.0);
		Arena.Near(FVector::Dist(Bag.GetComponentLocation(), Home), 0.0, 1.0, TEXT("parada sem ninguém por perto"));

		const FVector End = Walk();
		Arena.Check(Free.Y < -100.0, TEXT("o herói atravessa o lugar da peça"), FString::Printf(TEXT("parou em %.0f"), Free.Y));
		Arena.Near(FVector::Dist(End, Free), 0.0, 0.5, TEXT("a peça não segura o herói"));
		Arena.Run(3.0);
		const double Pushed = FVector::Dist2D(Bag.GetComponentLocation(), Home);
		Arena.Check(Pushed > 40.0 && Pushed < 300.0, TEXT("quem passa empurra a peça, que não vai colada nele"), FString::Printf(TEXT("%.0f cm"), Pushed));

		Props.Restore();
		Arena.Step();
		Arena.Near(FVector::Dist(Bag.GetComponentLocation(), Home), 0.0, 1.0, TEXT("volta ao lugar"));

		// longe demais, a onda não chega
		Arena.Reset(FVector(0.0, 900.0, 0.0));
		Props.Wave(Home + FVector(500.0, 0.0, 0.0), 300.0, 1.6, 0.4);
		Arena.Run(1.0);
		Arena.Near(FVector::Dist(Bag.GetComponentLocation(), Home), 0.0, 1.0, TEXT("fora da onda"));

		Props.Wave(Home + FVector(150.0, 0.0, 0.0), 400.0, 1.6, 0.4);
		double Lowest = UE_BIG_NUMBER, Highest = 0.0;
		for (int32 Left = FMath::RoundToInt32(5.0 * Rate); Left > 0; --Left)
		{
			Arena.Step();
			Lowest = FMath::Min(Lowest, Bag.GetComponentLocation().Z);
			Highest = FMath::Max(Highest, Bag.GetComponentLocation().Z);
		}
		const FVector Moved = Bag.GetComponentLocation() - Home;
		Arena.Check(Moved.X < -30.0 && FMath::Abs(Moved.Y) < 15.0, TEXT("a onda empurra para fora"), Moved.ToString());
		Arena.Check(Highest > Home.Z + 4.0, TEXT("e levanta do chão"), FString::Printf(TEXT("%.1f cm"), Highest - Home.Z));
		Arena.Check(Lowest > 22.0, TEXT("sem entrar no chão"), FString::Printf(TEXT("centro a %.1f cm"), Lowest));
		const FVector Rest = Bag.GetComponentLocation();
		Arena.Run(0.5);
		Arena.Near(FVector::Dist(Bag.GetComponentLocation(), Rest), 0.0, 0.5, TEXT("e para"));
		AddInfo(FString::Printf(TEXT("%3.0f fps: empurrada %.0f cm, a onda leva %.0f cm e levanta %.0f"), Rate, Pushed, Moved.Size2D(), Highest - Home.Z));
	}
	return !HasAnyErrors();
}

/** Peça que barra o caminho: inclina com o golpe, para o lado do golpe, sem entrar no chão, e volta exatamente ao lugar. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindRockingPropsTest, "ProjetoMind.Aderecos.Balanco", MindGameTestFlags)
bool FMindRockingPropsTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate, false);
		UMindProps& Props = UMindProps::Get(Arena.World());
		UStaticMeshComponent& Crate = AddProp(Arena, FVector(0.0, -200.0, 0.0), 60.0, TEXT("balanca"));
		Props.FindProps();
		int32 Knocks = 0;
		Props.OnKnocked.AddLambda([&](const FVector&, bool bLoose, double) { Knocks += !bLoose; });
		const FTransform Home = Crate.GetComponentTransform();

		Props.Strike(Home.GetLocation() + FVector(-60.0, 0.0, 0.0), 80.0, FVector(430.0, 0.0, 0.0));
		double Most = 0.0, First = 0.0, Deepest = 0.0;
		for (int32 Left = FMath::RoundToInt32(3.0 * Rate); Left > 0; --Left)
		{
			Arena.Step();
			const double Tilt = TiltOf(Crate);
			if (Tilt > Most)
			{
				Most = Tilt;
				First = Crate.GetUpVector().X;
			}
			// a quina mais baixa da base
			const FVector Side = Crate.GetForwardVector() * 30.0;
			const FVector Foot = Crate.GetComponentLocation() - Crate.GetUpVector() * 30.0;
			Deepest = FMath::Min(Deepest, FMath::Min((Foot + Side).Z, (Foot - Side).Z));
		}
		Arena.Check(Knocks == 1, TEXT("avisa uma vez"), FString::FromInt(Knocks));
		Arena.Check(Most > 1.5 && Most < 7.0 && First > 0.0, TEXT("inclina para o lado do golpe"), FString::Printf(TEXT("%.1f graus, %.2f"), Most, First));
		Arena.Check(Deepest > -0.5, TEXT("a base não entra no chão"), FString::Printf(TEXT("%.2f cm"), Deepest));
		Arena.Check(Crate.GetComponentTransform().Equals(Home, 1e-3), TEXT("volta ao lugar"), Crate.GetComponentTransform().ToHumanReadableString());

		Props.Strike(Home.GetLocation() + FVector(-300.0, 0.0, 0.0), 80.0, FVector(430.0, 0.0, 0.0));
		Arena.Step();
		Arena.Check(Knocks == 1 && TiltOf(Crate) < 1e-3, TEXT("golpe longe não mexe"), FString::FromInt(Knocks));
		AddInfo(FString::Printf(TEXT("%3.0f fps: inclina %.1f graus"), Rate, Most));
	}
	return !HasAnyErrors();
}

#endif
