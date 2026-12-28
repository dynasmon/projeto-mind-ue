#include "Fx/MindEclipseView.h"

#include "Combat/MindEclipse.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Fx/MindEffects.h"
#include "Player/MindHero.h"

namespace
{
	const FVector Up = FVector::UpVector;
	constexpr double Tau = UE_DOUBLE_TWO_PI;

	/** O sol nasce baixo e sobe enquanto cresce. */
	constexpr double SunIn = 1.1;
	constexpr double SunLow = 600.0;
	constexpr double SunHigh = 1050.0;
	/** Metade do lado do quadrado dele: a bola ocupa `SunHole` disso, e a coroa, o resto. */
	constexpr double SunSize = 850.0;
	constexpr float SunHole = 0.30f;
	/** Encolhe pouco antes de desabar. */
	constexpr double SunShrink = 0.35;
	constexpr double LampDrop = 150.0;
	/** As luzes daqui ficam no alto, e a força das outras é acertada para 1,5 m: estas valem o mesmo que no original quando chegam ao chão. */
	constexpr double LampForce = 6.6;
	constexpr double FallForce = 19.0;
	/** Mais forte que no original: aqui o chão é molhado e tem relevo, e um selo fraco se perde nele. */
	constexpr double SealForce = 0.6;
	constexpr double SuckHeight = 650.0;
	/** Quando brota o primeiro pináculo e em quanto tempo cresce o grupo todo. */
	constexpr double SpireFrom = 0.80;
	constexpr double SpireGrow = 1.6;
	constexpr double SpireFade = 0.75;
	constexpr double SealFade = 0.8;

	FVector Around(double Angle) { return FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0); }
	FLinearColor Clear(const FLinearColor& Color, float Alpha) { return FLinearColor(Color.R, Color.G, Color.B, Alpha); }
	FLinearColor Plume() { return MindEffects::Color(0.02, 0.02, 0.03); }

	/** Os três anéis num grupo só: o atraso de cada pináculo vai na própria cópia. */
	TArray<FMindCopy> PlaceSpires(const FVector& Home)
	{
		TArray<FMindCopy> Result;
		const TArray<FMindEclipseRing>& Rings = MindData::Rules().Eclipse.Rings;
		for (int32 Ring = 0; Ring < Rings.Num(); ++Ring)
		{
			for (int32 Index = 0; Index < Rings[Ring].Pinnacles; ++Index)
			{
				// um anel sim, outro não, começa no vão do anterior; os de fora se inclinam mais
				const FVector Out = Around(Tau * (Index + 0.5 * (Ring % 2)) / Rings[Ring].Pinnacles);
				const FQuat Lean = FRotationMatrix::MakeFromZX(Up + Out * 0.10 * (Ring - 0.4), Out).ToQuat();
				const FVector Size(FMath::FRandRange(0.62, 0.80) * (1.0 + 0.12 * Ring));
				Result.Add({ FTransform(Lean, Home + Out * Rings[Ring].Radius, Size), static_cast<float>((Rings[Ring].Time - SpireFrom) / SpireGrow + FMath::FRandRange(0.0, 0.03)), FMath::FRand() });
			}
		}
		return Result;
	}
}

void FMindEclipseView::Handle(UMindFx& Fx, const AMindHero& Hero, EMindEclipseBeat Beat, int32 Ring)
{
	const FVector& Home = Hero.Eclipse().GetHome();
	switch (Beat)
	{
	case EMindEclipseBeat::Started:
		Open(Fx, Hero, Home);
		break;
	case EMindEclipseBeat::Ring:
		Raise(Fx, Home, Ring);
		break;
	case EMindEclipseBeat::Drag:
		Suck = Fx.Stream(TEXT("suck"), Home + Up * SuckHeight, Color, 1.0, 500.0);
		break;
	case EMindEclipseBeat::Fall:
		Fall(Fx, Home);
		break;
	case EMindEclipseBeat::Ended:
		// interrompida, some tudo na hora; no fim normal as peças já foram soltas
		for (FMindFxHandle* Piece : { &Sun, &Lamp, &Seal, &Spires, &Suck })
		{
			Fx.Release(*Piece);
		}
		break;
	default:
		break;
	}
}

void FMindEclipseView::Open(UMindFx& Fx, const AMindHero& Hero, const FVector& Home)
{
	Color = Hero.GetWeapon().Color;
	const FVector At = Home + Up * SunLow;
	Seal = Fx.HoldSigil({ FMindSigil::EStyle::Cathedral, Home, MindData::Rules().Eclipse.Reach, Color, 0.0, 0.8, 0.35, false, SealForce });
	// na malha grande o sol não some quando o centro dele sai da tela
	Sun = Fx.HoldMesh(TEXT("mesh_line"), TEXT("sun"), FTransform(At), Clear(Color, 0.30f), FVector4f(1.0f, SunHole, 1.0f, 0.0f));
	// sem acender a neblina, que tiraria o preto da bola
	Lamp = Fx.HoldLamp(At, Color, LampForce, 2600.0, 0.0);
	Fx.Dim(Lamp, 0.0);
	Spires = Fx.HoldSwarm(TEXT("mesh_spire"), TEXT("body_spire"), PlaceSpires(Home), Color, SpireFrom, SpireGrow);
	Fx.Shock({ Home, 700.0, Color, 1.4, 0.6, true });
	Fx.Burst(TEXT("feather"), Hero.GetChest(), Up, Plume(), 1.0, 80.0);
}

void FMindEclipseView::Raise(UMindFx& Fx, const FVector& Home, int32 Ring)
{
	const double Radius = MindData::Rules().Eclipse.Rings[Ring].Radius;
	Fx.Shock({ Home, Radius * 1.25, Color, 1.3, 0.45, true });
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector At = Home + Around(Tau * (Index + FMath::FRand()) / 4.0) * Radius;
		Fx.Burst(TEXT("debris"), At, Up, MindEffects::Color(0.12, 0.12, 0.14), 0.9, 100.0);
		if (Index < 2)
		{
			Fx.Mark(EMindMark::Cracks, At, 220.0, Color, 3.0, 0.12);
		}
	}
}

void FMindEclipseView::Fall(UMindFx& Fx, const FVector& Home)
{
	const double Reach = MindData::Rules().Eclipse.Reach;
	const FLinearColor White = FLinearColor::White;
	const FVector Middle = Home + Up * 300.0;
	Fx.Release(Sun);
	Fx.Release(Lamp);
	Fx.Release(Suck);
	Fx.Release(Seal, SealFade);
	Fx.Release(Spires, SpireFade);
	Fx.Pillar({ Home, 460.0, 2600.0, Clear(Color, 0.75f), 0.85, 0.9, -2.6, 0.05 });
	Fx.Shock({ Home, Reach * 1.5, Color, 2.6, 0.8, true });
	Fx.Shock({ Middle, Reach * 0.8, Color, 1.6, 0.6 });
	Fx.Mark(EMindMark::Cracks, Home, Reach * 0.7, Color, 4.0, 0.12);
	MindEffects::Flare(Fx, Middle, White, 800.0, 0.18);
	Fx.Flash(Home + Up * 500.0, FMath::Lerp(Color, White, 0.4f), FallForce, 3000.0, 0.6);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector At = Home + Around(Tau * Index / 4.0) * 400.0 + Up * 250.0;
		Fx.Burst(TEXT("glass"), At, Up, Color, 1.0, 120.0);
		Fx.Burst(TEXT("mote"), At, Up, Color, 1.0, 200.0);
	}
	Fx.Burst(TEXT("raven"), Middle, Up, Color, 1.0, 150.0);
	Fx.Burst(TEXT("feather"), Home + Up * 400.0, Up, Plume(), 1.0, 200.0);
}

void FMindEclipseView::Update(UMindFx& Fx, const UMindEclipse& Mass)
{
	if (!Mass.IsActive())
	{
		return;
	}
	const double Time = Mass.GetTime();
	const double Fall = MindData::Rules().Eclipse.Fall;
	const double Growth = 1.0 - FMath::Cube(1.0 - FMath::Min(Time / SunIn, 1.0));
	const FVector At = Mass.GetHome() + Up * FMath::Lerp(SunLow, SunHigh, Growth);
	const double Half = SunSize * Growth * (1.0 + 0.02 * FMath::Sin(Time * 17.0)) * (1.0 - 0.55 * MindMath::SmoothStep(Fall - SunShrink, Fall, Time));
	Fx.Move(Sun, FTransform(At));
	Fx.Form(Sun, FVector4f(FMath::Max(Half, 5.0), SunHole, 1.0f, Growth));
	Fx.Move(Lamp, FTransform(At - Up * LampDrop));
	Fx.Dim(Lamp, Growth);
}
