#include "Fx/MindSpellView.h"

#include "Combat/MindCombat.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Enemies/MindEnemy.h"
#include "Enemies/MindHexes.h"
#include "Engine/World.h"
#include "Fx/MindEffects.h"
#include "Horde/MindHorde.h"
#include "Horde/MindPortal.h"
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

	// --- orbe do xamã: caveira em chamas que olha para onde voa ---
	constexpr double SkullSize = 1.35;
	constexpr double SkullRoll = 0.22;
	/** As chamas nascem na nuca: o rosto fica limpo. */
	constexpr double NapeBehind = 26.0;
	constexpr double NapeAbove = 4.0;

	// --- portão aberto ---
	constexpr double RimLow = 20.0;
	constexpr double RimHigh = 320.0;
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
	ShowWaves(Fx, Hero);
	ShowOrbs(Fx);
	ShowPlagues(Fx);
	ShowWarnings(Fx);
	ShowEssences(Fx);
	ShowGates(Fx);
}

void FMindSpellView::ShowWaves(UMindFx& Fx, const AMindHero& Hero)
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

void FMindSpellView::ShowOrbs(UMindFx& Fx)
{
	const FLinearColor Green = MindData::Rules().SpellFx.Hex;
	const auto GetNape = [](const FMindHexOrb& Orb) { return Orb.At - Orb.Velocity.GetSafeNormal() * NapeBehind + Up * NapeAbove; };
	const auto GetSkull = [&](const FMindHexOrb& Orb)
	{
		// o rosto da malha olha para +Y
		const FQuat Turn = FRotationMatrix::MakeFromYZ(Orb.Velocity, Up).ToQuat() * FQuat(FVector::YAxisVector, FMath::Sin(Fx.GetWorld()->GetTimeSeconds() * 11.0) * SkullRoll);
		return FTransform(Turn, Orb.At, FVector(SkullSize));
	};
	Sync<FMindHexOrb>(Fx, Orbs, Fx.GetWorld()->GetSubsystem<UMindHexes>()->GetOrbs(), [&](const FMindHexOrb& Orb, FShown& Entry)
	{
		Entry.Pieces = {
			Fx.HoldMesh(TEXT("mesh_skull"), TEXT("skull"), GetSkull(Orb), Green),
			Fx.HoldTail(Green, 13.0, 14.0 / 60.0),
			Fx.HoldLamp(Orb.At, Green, 1.6, 450.0),
			Fx.Stream(TEXT("wake"), GetNape(Orb), Green, 1.0),
			Fx.Stream(TEXT("lick"), GetNape(Orb), Green, 0.5)
		};
	}, [&](const FMindHexOrb& Orb, FShown& Entry)
	{
		Fx.Move(Entry.Pieces[0], GetSkull(Orb));
		Fx.Move(Entry.Pieces[1], FTransform(Orb.At));
		Fx.Move(Entry.Pieces[2], FTransform(Orb.At));
		Fx.Move(Entry.Pieces[3], FTransform(GetNape(Orb)));
		Fx.Move(Entry.Pieces[4], FTransform(GetNape(Orb)));
	});
}

void FMindSpellView::ShowPlagues(UMindFx& Fx)
{
	Sync<FMindPlague>(Fx, Plagues, Fx.GetWorld()->GetSubsystem<UMindHexes>()->GetPlagues(), [&](const FMindPlague& Plague, FShown& Entry)
	{
		Entry.Pieces = { Fx.HoldDanger(Plague.At, Plague.Radius, MindEffects::Color(0.45, 1.0, 0.25)) };
	}, [&](const FMindPlague& Plague, FShown& Entry)
	{
		Fx.Fill(Entry.Pieces[0], 1.0 - Plague.Left / MindData::Rules().Hexes.PlagueDelay);
	});
}

void FMindSpellView::ShowWarnings(UMindFx& Fx)
{
	struct FItem
	{
		int32 Id;
		FMindWarning Warning;
	};
	TArray<FItem> Items;
	for (const AMindEnemy* Enemy : UMindHorde::Get(*Fx.GetWorld()).Living)
	{
		if (const TOptional<FMindWarning> Warning = Enemy->GetWarning())
		{
			Items.Add({ static_cast<int32>(Enemy->GetUniqueID()), *Warning });
		}
	}
	Sync<FItem>(Fx, Warnings, Items, [&](const FItem& Item, FShown& Entry)
	{
		Entry.Pieces = { Fx.HoldDanger(Item.Warning.At, Item.Warning.Radius, MindEffects::Color(1.0, 0.16, 0.08)) };
	}, [&](const FItem& Item, FShown& Entry)
	{
		Fx.Move(Entry.Pieces[0], FTransform(Item.Warning.At));
		Fx.Fill(Entry.Pieces[0], Item.Warning.Share);
	});
}

void FMindSpellView::ShowEssences(UMindFx& Fx)
{
	const auto GetBall = [](const FMindEssence& Essence) { return FTransform(FQuat::Identity, Essence.At, FVector(0.085)); };
	Sync<FMindEssence>(Fx, Essences, UMindHorde::Get(*Fx.GetWorld()).GetEssences(), [&](const FMindEssence& Essence, FShown& Entry)
	{
		Entry.Pieces = { Fx.HoldMesh(TEXT("mesh_ball"), TEXT("orb"), GetBall(Essence), MindEffects::Color(1.0, 0.16, 0.22), FVector4f(0.25f, 0.0f, 0.0f, 0.0f)), Fx.HoldTail(MindEffects::Color(1.0, 0.12, 0.18), 7.0, 18.0 / 60.0) };
	}, [&](const FMindEssence& Essence, FShown& Entry)
	{
		Fx.Move(Entry.Pieces[0], GetBall(Essence));
		Fx.Move(Entry.Pieces[1], FTransform(Essence.At));
	});
}

/** Do portão aberto escapa fumaça, e descargas correm pelo aro. */
void FMindSpellView::ShowGates(UMindFx& Fx)
{
	struct FItem
	{
		int32 Id;
		const AMindPortal* Gate;
	};
	TArray<FItem> Items;
	for (const AMindPortal* Gate : UMindHorde::Get(*Fx.GetWorld()).GetGates())
	{
		if (Gate->IsReady())
		{
			Items.Add({ static_cast<int32>(Gate->GetUniqueID()), Gate });
		}
	}
	Sync<FItem>(Fx, Gates, Items, [&](const FItem& Item, FShown& Entry)
	{
		const FTransform& At = Item.Gate->GetActorTransform();
		Entry.Pieces = { Fx.Stream(TEXT("shade"), At.TransformPosition(FVector(40.0, 0.0, 40.0)), Item.Gate->GetColor(), 0.5, 110.0), Fx.Stream(TEXT("mote"), At.TransformPosition(FVector(0.0, 0.0, 180.0)), Item.Gate->GetColor(), 0.6, 140.0) };
	}, [&](const FItem& Item, FShown& Entry)
	{
		Entry.Clock -= Fx.GetWorld()->GetDeltaSeconds();
		if (Entry.Clock > 0.0)
		{
			return;
		}
		Entry.Clock = FMath::FRandRange(0.10, 0.45);
		const double Side = FMath::RandBool() ? 1.0 : -1.0;
		const double Half = MindData::Rules().Portal.Half;
		const double Tall = FMath::FRandRange(RimLow, RimHigh);
		const FTransform& At = Item.Gate->GetActorTransform();
		Fx.Bolt(At.TransformPosition(FVector(30.0, Side * Half, Tall)), At.TransformPosition(FVector(FMath::FRandRange(50.0, 110.0), Side * (Half + FMath::FRandRange(-90.0, 90.0)), FMath::Max(5.0, Tall + FMath::FRandRange(-120.0, 120.0)))), Item.Gate->GetColor(), 3.5, 0.14, 0.24);
	});
}

void FMindSpellView::Clear(UMindFx& Fx)
{
	for (FShownMap* Shown : { &Waves, &Orbs, &Plagues, &Warnings, &Essences, &Gates })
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
