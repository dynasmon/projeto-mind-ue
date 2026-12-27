#include "Fx/MindSpellView.h"

#include "Combat/MindCombat.h"
#include "Core/MindMath.h"
#include "Data/MindWeaponData.h"
#include "Engine/World.h"
#include "Player/MindHero.h"

namespace
{
	const FVector Up = FVector::UpVector;

	// --- Onda Carmesim ---
	constexpr double WaveTilt = 0.42;
	constexpr double WaveFade = 0.30;
	/** Tamanho no começo e quanto cresce por segundo. A malha do arco já nasce com 0,88 do raio. */
	constexpr double WaveSize = 1.15 / 0.88;
	constexpr double WaveGrowth = 1.2 / 0.88;
	constexpr double WaveSparks = 0.05;
}

template <typename TItem>
void FMindSpellView::Sync(UMindFx& Fx, FShownMap& Shown, const TArray<TItem>& Items, TFunctionRef<void(const TItem&, FShown&)> Make, TFunctionRef<void(const TItem&, FShown&)> Move)
{
	for (auto& [Id, Entry] : Shown)
	{
		Entry.bSeen = false;
	}
	for (const TItem& Item : Items)
	{
		FShown* Entry = Shown.Find(Item.Id);
		if (!Entry)
		{
			Entry = &Shown.Add(Item.Id);
			Make(Item, *Entry);
		}
		Entry->bSeen = true;
		Move(Item, *Entry);
	}
	for (auto It = Shown.CreateIterator(); It; ++It)
	{
		if (!It.Value().bSeen)
		{
			for (FMindFxHandle& Piece : It.Value().Pieces)
			{
				Fx.Release(Piece);
			}
			It.RemoveCurrent();
		}
	}
}

void FMindSpellView::Update(UMindFx& Fx, const AMindHero& Hero)
{
	const double Delta = Fx.GetWorld()->GetDeltaSeconds();

	const auto GetArc = [](const FMindWave& Wave)
	{
		// o arco da malha abre para -Y
		const FQuat Turn = FRotator(0.0, MindMath::YawOf(Wave.Direction) + 90.0, 0.0).Quaternion() * FQuat(FVector::YAxisVector, -WaveTilt);
		return FTransform(Turn, Wave.At, FVector(WaveSize + WaveGrowth * Wave.Age));
	};
	Sync<FMindWave>(Fx, Waves, Hero.Combat().GetWaves(), [&](const FMindWave& Wave, FShown& Entry)
	{
		Entry.Pieces = { Fx.HoldCrescent(GetArc(Wave), Wave.Attack->Color, FMindWave::Life - WaveFade, WaveFade), Fx.HoldLamp(Wave.At, Wave.Attack->Color, 5.0, 700.0) };
	}, [&](const FMindWave& Wave, FShown& Entry)
	{
		Fx.Move(Entry.Pieces[0], GetArc(Wave));
		Fx.Move(Entry.Pieces[1], FTransform(Wave.At - Up * 20.0));
		Fx.Dim(Entry.Pieces[1], FMath::Clamp((FMindWave::Life - Wave.Age) / WaveFade, 0.0, 1.0));
		Entry.Clock -= Delta;
		if (Entry.Clock <= 0.0)
		{
			// a lâmina passa rente à pedra
			Entry.Clock += WaveSparks;
			Fx.Burst(TEXT("sparks"), FVector(Wave.At.X, Wave.At.Y, Fx.GetFloor(Wave.At) + 5.0), (Up - Wave.Direction * 0.66).GetSafeNormal(), Wave.Attack->Color, 0.5);
		}
	});
}

void FMindSpellView::Clear(UMindFx& Fx)
{
	for (FShownMap* Shown : { &Waves })
	{
		for (auto& [Id, Entry] : *Shown)
		{
			for (FMindFxHandle& Piece : Entry.Pieces)
			{
				Fx.Release(Piece);
			}
		}
		Shown->Reset();
	}
}
