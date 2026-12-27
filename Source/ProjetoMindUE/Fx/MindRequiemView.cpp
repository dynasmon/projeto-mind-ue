#include "Fx/MindRequiemView.h"

#include "Combat/MindRequiem.h"
#include "Combat/MindTarget.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/World.h"
#include "Fx/MindEffects.h"
#include "Player/MindHero.h"

namespace
{
	constexpr double ThinTime = 0.10;
	constexpr double WideCut = 9.0;
	constexpr double ThinCut = 1.6;
	/** No estalo todos os cortes se abrem. */
	constexpr double OpenCut = 3.5;
	constexpr double CutFade = 0.42;
	/** Só os primeiros alvos ganham sangue, e menos ainda as pétalas. */
	constexpr int32 MaxBlood = 10;
	constexpr int32 MaxPetals = 5;
	/** A malha olha para +Y. */
	constexpr double MeshYaw = -90.0;
}

void FMindRequiemView::Handle(UMindFx& Fx, AMindHero& Hero, EMindRequiemBeat Beat, const FVector& From, const FVector& To)
{
	const FLinearColor& Red = MindData::Rules().Requiem.Red;
	const FVector Up = FVector::UpVector;
	switch (Beat)
	{
	case EMindRequiemBeat::Started:
		Fx.Shock({ From, 500.0, Red, 2.0, 0.5, false, true });
		Fx.Sigil({ FMindSigil::EStyle::Rose, To, 320.0, Red, 3.2, 0.35, 0.7, true });
		break;
	case EMindRequiemBeat::Vanished:
		Fx.Ghost(Hero.Parts, Red, 0.5);
		Fx.Burst(TEXT("feather"), From, Up, MindEffects::Color(0.02, 0.01, 0.015), 1.0, 50.0);
		break;
	case EMindRequiemBeat::Cut:
	{
		Cuts.Add({ Fx.HoldCut(From, To, Red, WideCut), Fx.GetWorld()->GetTimeSeconds() });
		// o vulto do herói atravessa junto com o corte
		const FVector Way = To - From;
		Fx.Ghost(Hero.Parts, FLinearColor::White, 0.22, FTransform(FRotator(0.0, MindMath::YawOf(Way) + MeshYaw, 0.0), FVector(To.X, To.Y, FMath::Max(Fx.GetFloor(To), Hero.GetFeet().Z - 50.0))));
		break;
	}
	case EMindRequiemBeat::Returned:
		Fx.Ghost(Hero.Parts, Red, 0.4);
		break;
	case EMindRequiemBeat::Click:
		Click(Fx, Hero, To);
		break;
	case EMindRequiemBeat::Ended:
		// interrompido, os cortes somem na hora; no fim normal já se foram
		for (FCut& Cut : Cuts)
		{
			Fx.Release(Cut.Line);
		}
		Cuts.Reset();
		break;
	default:
		break;
	}
}

void FMindRequiemView::Click(UMindFx& Fx, AMindHero& Hero, const FVector& Home)
{
	const FMindRequiemRules& Rules = MindData::Rules().Requiem;
	for (FCut& Cut : Cuts)
	{
		Fx.Tune(Cut.Line, 1.0, ThinCut + OpenCut);
		Fx.Release(Cut.Line, CutFade);
	}
	Cuts.Reset();
	Fx.Shock({ Home + FVector(0.0, 0.0, 120.0), Rules.Reach * 0.7, Rules.Red, 2.2, 0.7, false, true });
	Fx.Shock({ Home, Rules.Reach, Rules.Red, 1.2, 0.8, true, true });
	int32 Count = 0;
	for (const UMindTarget* Target : UMindTargets::Alive(*Hero.GetWorld()))
	{
		if (FVector::Dist(Target->GetFeet(), Home) > Rules.Reach || ++Count > MaxBlood)
		{
			continue;
		}
		const FVector At = Target->GetCenter();
		Fx.Burst(TEXT("blood"), At, FVector(FMath::FRandRange(-1.0, 1.0), FMath::FRandRange(-1.0, 1.0), 0.8).GetSafeNormal(), MindEffects::Color(0.20, 0.004, 0.012));
		if (Count <= MaxPetals)
		{
			Fx.Burst(TEXT("petal"), At, FVector::UpVector, MindEffects::Color(0.6, 0.01, 0.03), 0.8, 40.0);
			MindEffects::Flare(Fx, At, Rules.Red, 200.0, 0.16);
			Fx.Flash(At, Rules.Red, 2.4, 600.0, 0.35);
		}
	}
}

void FMindRequiemView::Update(UMindFx& Fx, double Now)
{
	for (const FCut& Cut : Cuts)
	{
		if (const double Age = Now - Cut.Born; Age < 2.0 * ThinTime)
		{
			const double K = FMath::Min(Age / ThinTime, 1.0);
			Fx.Tune(Cut.Line, FMath::Lerp(1.0, 0.55, K), FMath::Lerp(WideCut, ThinCut, K));
		}
	}
}
