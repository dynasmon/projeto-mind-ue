#include "Fx/MindMageView.h"

#include "Combat/MindMage.h"
#include "Combat/MindTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Enemies/MindEnemy.h"
#include "Engine/World.h"
#include "Fx/MindEffects.h"
#include "Player/MindHero.h"

namespace
{
	using EStyle = FMindSigil::EStyle;

	const FVector Up = FVector::UpVector;
	const FLinearColor White = FLinearColor::White;
	constexpr double Tau = UE_DOUBLE_TWO_PI;

	// a cor é a do foco que lançou a magia: trocar de foco no meio dela não a muda
	const FLinearColor& Moon() { return MindData::Rules().SpellFx.Moon; }
	const FLinearColor& Blood() { return MindData::Rules().SpellFx.Blood; }
	const FLinearColor& Storm() { return MindData::Rules().SpellFx.Storm; }
	FLinearColor Gore() { return MindEffects::Color(0.16, 0.004, 0.012); }
	FLinearColor Petal() { return MindEffects::Color(0.5, 0.01, 0.03); }
	FLinearColor Rubble() { return MindEffects::Color(0.13, 0.12, 0.15); }
	FLinearColor Plume() { return MindEffects::Color(0.03, 0.03, 0.05); }

	double Rand(double Half) { return FMath::FRandRange(-Half, Half); }
	double Rand(double Least, double Most) { return FMath::FRandRange(Least, Most); }
	FVector Around(double Angle) { return FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0); }
	FVector Above(const FVector& At, double Rise) { return At + Up * Rise; }
	FQuat Turned(const FVector& Axis, double Angle) { return FQuat(Axis, Angle); }
	/** Chega depressa e assenta: de 0 a 1 em `Whole` segundos. */
	double Settle(double Time, double Whole, double Power) { return 1.0 - FMath::Pow(1.0 - FMath::Clamp(Time / Whole, 0.0, 1.0), Power); }
	/** Seis segundos depois de `Every`, outra vez: verdadeiro de tantos em tantos segundos. */
	bool Beats(double& Clock, double Every)
	{
		if (Clock > 0.0)
		{
			return false;
		}
		Clock = FMath::Max(Clock + Every, 0.0);
		return true;
	}

	/** Um instante de uma magia: de onde ela sai, para onde vai e quem a faz. */
	struct FScene
	{
		UMindFx& Fx;
		const AMindHero& Hero;
		const FMindAttack& Attack;
		FVector From;
		FVector To;
		/** Raio da magia. */
		double R;
		FVector Feet;
		FVector Ahead;
		double Yaw;
	};

	// --- cajado: luar -------------------------------------------------------------------------------

	/** Coluna de luar que cai do céu. `K`: força. */
	void DropMoonlight(UMindFx& Fx, const FVector& At, double R, double K)
	{
		Fx.Sigil({ EStyle::Moon, At, R * 1.12, Moon(), 1.1, 0.12, 1.1 });
		Fx.Pillar({ At, R * 0.60, 1500.0, Moon(), 0.62 * K, 0.75, -1.4, 0.07 });
		Fx.Pillar({ At, R * 0.98, 700.0, Moon(), 0.85 * K, 0.05, -0.7, 0.10 });
		Fx.Shock({ At, R * 1.7, Moon(), 1.1, 0.42, true });
		Fx.Mark(EMindMark::Cracks, At, R * 1.05, Moon(), 1.8, 0.12);
		Fx.Burst(TEXT("mote"), Above(At, 30.0), Up, Moon(), 1.0, R * 0.7);
		Fx.Burst(TEXT("debris"), At, Up, Rubble(), 0.6, R * 0.4);
		Fx.Flash(Above(At, 140.0), Moon(), 9.0 * K, R * 4.0, 0.45);
		MindEffects::Flare(Fx, Above(At, 60.0), Moon(), 280.0, 0.18);
	}

	void CastPlenilune(const FScene& S) { DropMoonlight(S.Fx, S.To, S.R, 1.0); }
	void DropColumn(const FScene& S) { DropMoonlight(S.Fx, S.To, S.R, 0.8); }

	/** Três luas crescentes giram em volta do mago. */
	void CastWaning(const FScene& S)
	{
		S.Fx.Sigil({ EStyle::Moon, S.Feet, S.R, Moon(), 0.8, 0.14, 2.6 });
		for (int32 Index = 0; Index < 3; ++Index)
		{
			S.Fx.Crescent(Above(S.Feet, 75.0 + 35.0 * Index), S.Yaw - 120.0 * Index, 180.0 - 9.2 * (Index - 1), S.R * 0.95, Moon(), 0.34);
		}
		S.Fx.Shock({ S.Feet, S.R * 1.35, Moon(), 1.0, 0.4, true });
		S.Fx.Burst(TEXT("mote"), Above(S.Feet, 80.0), Up, Moon(), 0.9, S.R * 0.6);
		S.Fx.Flash(Above(S.Feet, 100.0), Moon(), 6.5, S.R * 2.4, 0.32);
	}

	/** As quatro cores dos vitrais: a do caco que cai é a do que se parte no mesmo lugar. */
	FLinearColor GetPane(const FVector& At)
	{
		switch (FMath::FloorToInt32(FMath::Abs(At.X) + FMath::Abs(At.Y)) % 4)
		{
		case 0: return MindEffects::Color(1.0, 0.25, 0.3);
		case 1: return MindEffects::Color(0.35, 0.5, 1.0);
		case 2: return MindEffects::Color(1.0, 0.7, 0.3);
		default: return MindEffects::Color(0.7, 0.35, 1.0);
		}
	}

	void ShatterGlass(const FScene& S)
	{
		const FLinearColor Pane = GetPane(S.To);
		S.Fx.Burst(TEXT("glass"), Above(S.To, 15.0), Up, Pane, 0.75, 20.0);
		S.Fx.Shock({ S.To, 170.0, Pane, 0.8, 0.28, true });
		MindEffects::Flare(S.Fx, Above(S.To, 30.0), FMath::Lerp(Pane, White, 0.3f), 180.0, 0.14);
		S.Fx.Flash(Above(S.To, 50.0), Pane, 3.4, 450.0, 0.2);
	}

	/** O sol negro desaba. */
	void BurstSun(const FScene& S)
	{
		S.Fx.Shock({ S.From, S.R * 0.85, Moon(), 2.6, 0.5 });
		S.Fx.Shock({ S.To, S.R * 1.5, Moon(), 2.0, 0.55, true });
		S.Fx.Pillar({ S.To, S.R * 0.42, 1800.0, Moon(), 0.7, 0.9, -2.0, 0.05 });
		S.Fx.Mark(EMindMark::Cracks, S.To, S.R * 0.85, Moon(), 2.8, 0.12);
		for (int32 Index = 0; Index < 2; ++Index)
		{
			S.Fx.Burst(TEXT("mote"), S.From, Up, Moon(), 1.0, 80.0);
		}
		S.Fx.Burst(TEXT("feather"), S.From, Up, Plume(), 1.0, 80.0);
		S.Fx.Burst(TEXT("debris"), S.To, Up, Rubble(), 1.0, 120.0);
		MindEffects::Flare(S.Fx, S.From, White, 600.0, 0.22);
		S.Fx.Flash(S.From, Moon(), 13.0, S.R * 3.0, 0.55);
	}

	// --- anel: sangue -------------------------------------------------------------------------------

	void CastWhip(const FScene& S)
	{
		const FVector At = Above(S.Feet, 105.0) + S.Ahead * 30.0;
		S.Fx.Crescent(At, S.Yaw, S.Attack.CrescentTilt, S.R * 0.98, Blood(), 0.34);
		S.Fx.Crescent(Above(At, 12.0), S.Yaw, S.Attack.CrescentTilt - 9.0, S.R * 0.80, MindEffects::Color(1.0, 0.45, 0.5), 0.26);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FVector Way = Turned(Up, FMath::Lerp(0.9, -0.9, Index / 3.0)).RotateVector(S.Ahead);
			S.Fx.Burst(TEXT("blood"), At + Way * S.R * 0.7, Way, Gore(), 0.5);
		}
		S.Fx.Burst(TEXT("petal"), At + S.Ahead * 160.0, Up, Petal(), 0.6, 90.0);
		S.Fx.Flash(At + S.Ahead * 150.0, Blood(), 4.0, 650.0, 0.22);
	}

	/** Uma rosa de cortes se abre em volta do mago. */
	void CastRose(const FScene& S)
	{
		S.Fx.Sigil({ EStyle::Rose, S.Feet, S.R, Blood(), 0.8, 0.14, -2.0 });
		for (int32 Index = 0; Index < 2; ++Index)
		{
			S.Fx.Burst(TEXT("petal"), Above(S.Feet, 100.0), Up, MindEffects::Color(0.55, 0.01, 0.03), 1.0, 70.0);
		}
		for (int32 Index = 0; Index < 5; ++Index)
		{
			S.Fx.Crescent(Above(S.Feet, 100.0), S.Yaw - 72.0 * Index, -110.0, S.R * 0.8, Blood(), 0.30);
		}
		S.Fx.Shock({ S.Feet, S.R * 1.3, Blood(), 0.9, 0.38, true });
		S.Fx.Flash(Above(S.Feet, 100.0), Blood(), 6.5, S.R * 2.4, 0.32);
	}

	/** Um espinho inclinado para `Lean`, virado ao acaso. */
	FMindCopy MakeThorn(const FVector& At, const FVector& Lean, double Size, double Delay)
	{
		const FQuat Turn = FRotationMatrix::MakeFromZ(Up + Lean).ToQuat() * Turned(FVector::ZAxisVector, Rand(0.0, Tau));
		return { FTransform(Turn, At, FVector(Size)), static_cast<float>(Delay), FMath::FRand() };
	}

	/** Reparte os espinhos entre as três malhas. */
	void SproutThorns(UMindFx& Fx, const TArray<FMindCopy>& Thorns, double Grow, double Stay)
	{
		const TCHAR* const Kinds[] = { TEXT("mesh_thorn_a"), TEXT("mesh_thorn_b"), TEXT("mesh_thorn_c") };
		for (int32 Kind = 0; Kind < 3; ++Kind)
		{
			TArray<FMindCopy> Same;
			for (int32 Index = Kind; Index < Thorns.Num(); Index += 3)
			{
				Same.Add(Thorns[Index]);
			}
			Fx.Sprout(Kinds[Kind], TEXT("body_thorn"), Same, Blood(), Grow, Stay, 0.55);
		}
	}

	/** Espinhos sob o alvo, em dois anéis: os de dentro fecham sobre ele. */
	void CastImpale(const FScene& S)
	{
		struct FRing
		{
			int32 Count;
			double Out;
			double Size;
			double Delay;
		};
		TArray<FMindCopy> Thorns = { MakeThorn(S.To, FVector::ZeroVector, 1.55, 0.0) };
		for (const FRing& Ring : { FRing{ 7, 0.45, 1.15, 0.10 }, FRing{ 12, 0.85, 0.85, 0.24 } })
		{
			for (int32 Index = 0; Index < Ring.Count; ++Index)
			{
				const FVector Way = Around(Tau * Index / Ring.Count + Ring.Out);
				Thorns.Add(MakeThorn(S.To + Way * S.R * Ring.Out, Way * (Index % 3 ? -0.45 : 0.35), Ring.Size * Rand(0.85, 1.15), Ring.Delay + Rand(0.0, 0.1)));
			}
		}
		SproutThorns(S.Fx, Thorns, 0.34, 0.75);
		S.Fx.Sigil({ EStyle::Rose, S.To, S.R * 1.2, Blood(), 1.35, 0.10, 0.8 });
		S.Fx.Mark(EMindMark::Cracks, S.To, S.R * 1.2, Blood(), 2.4, 0.12);
		S.Fx.Mark(EMindMark::Blood, S.To, S.R * 0.9, MindEffects::Color(0.35, 0.01, 0.02), 5.0, 0.3);
		S.Fx.Shock({ S.To, S.R * 1.6, Blood(), 1.1, 0.4, true });
		for (int32 Index = 0; Index < 3; ++Index)
		{
			S.Fx.Burst(TEXT("blood"), Above(S.To, 60.0), Up, Gore());
		}
		S.Fx.Burst(TEXT("petal"), Above(S.To, 140.0), Up, Petal(), 1.0, S.R * 0.6);
		S.Fx.Burst(TEXT("debris"), S.To, Up, Rubble(), 0.8, S.R * 0.5);
		S.Fx.Flash(Above(S.To, 120.0), Blood(), 8.0, S.R * 3.6, 0.45);
	}

	/** A lança escarlate estoura no fim do caminho. */
	void BurstLance(const FScene& S)
	{
		S.Fx.Shock({ S.From, 260.0, Blood(), 2.0, 0.4 });
		S.Fx.Mark(EMindMark::Blood, S.To, 240.0, MindEffects::Color(0.35, 0.01, 0.02), 6.0, 0.2);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			S.Fx.Burst(TEXT("blood"), S.From, FVector(Rand(1.0), Rand(1.0), 0.7), Gore());
		}
		S.Fx.Burst(TEXT("petal"), S.From, Up, Petal(), 1.0, 80.0);
		S.Fx.Burst(TEXT("flame"), S.From, Up, Blood(), 0.8, 60.0);
		MindEffects::Flare(S.Fx, S.From, Blood(), 420.0, 0.2);
		S.Fx.Flash(S.From, Blood(), 9.0, 1000.0, 0.4);
	}

	// --- manopla: tempestade ------------------------------------------------------------------------

	/** Quatro garras paralelas. */
	void CastClaw(const FScene& S)
	{
		const FVector At = Above(S.Feet, 112.0) + S.Ahead * 35.0;
		const FVector Side = FVector::CrossProduct(Up, S.Ahead);
		const double Tilt = FMath::DegreesToRadians(S.Attack.CrescentTilt);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const double Off = (Index - 1.5) * 20.0;
			S.Fx.Crescent(At + (Up * FMath::Cos(Tilt) - Side * FMath::Sin(Tilt)) * Off, S.Yaw, S.Attack.CrescentTilt - 1.7 * Index, S.R * (0.92 - 0.05 * FMath::Abs(Index - 1.5)),
				FMath::Lerp(Storm(), White, Index % 2 ? 0.15f : 0.0f), 0.24);
		}
		for (int32 Index = 0; Index < 3; ++Index)
		{
			S.Fx.Bolt(At + Side * Rand(140.0) + Up * Rand(-60.0, 80.0), At + S.Ahead * Rand(140.0, S.R) + Side * Rand(120.0) + Up * Rand(70.0), Storm(), 4.5, 0.14, 0.24);
		}
		S.Fx.Burst(TEXT("bolt_spark"), At + S.Ahead * 160.0, S.Ahead + Up * 0.3, Storm(), 0.7);
		S.Fx.Flash(At + S.Ahead * 130.0, Storm(), 4.2, 600.0, 0.18);
	}

	/** Um leque de raios sai da palma. */
	void CastPalm(const FScene& S)
	{
		const FVector At = Above(S.Feet, 125.0) + S.Ahead * 80.0;
		S.Fx.Shock({ At + S.Ahead * 40.0, 170.0, Storm(), 2.4, 0.32 });
		for (int32 Index = 0; Index < 7; ++Index)
		{
			const FVector Way = Turned(Up, Rand(0.55)).RotateVector(S.Ahead) + Up * Rand(-0.16, 0.22);
			S.Fx.Bolt(At, At + Way * S.R * Rand(0.6, 1.0), Storm(), 7.5, Rand(0.12, 0.22), 0.20);
		}
		S.Fx.Burst(TEXT("bolt_spark"), At + S.Ahead * 100.0, S.Ahead + Up * 0.2, Storm());
		S.Fx.Burst(TEXT("flame"), At + S.Ahead * 60.0, Up, Storm(), 0.5, 30.0);
		S.Fx.Mark(EMindMark::Storm, S.Feet + S.Ahead * S.R * 0.5, S.R * 0.45, Storm(), 1.8, 0.12);
		MindEffects::Flare(S.Fx, At, FMath::Lerp(Storm(), White, 0.4f), 320.0, 0.16);
		S.Fx.Flash(At + S.Ahead * 100.0, Storm(), 7.0, 800.0, 0.24);
	}

	/** Trovão em volta do mago. */
	void CastThunder(const FScene& S)
	{
		S.Fx.Sigil({ EStyle::Storm, S.Feet, S.R, Storm(), 0.8, 0.10, 3.0 });
		S.Fx.Mark(EMindMark::Storm, S.Feet, S.R * 0.95, Storm(), 2.6, 0.12);
		for (int32 Index = 0; Index < 9; ++Index)
		{
			S.Fx.Bolt(Above(S.Feet, 50.0), S.Feet + Around(Tau * Index / 9.0 + 0.2) * S.R + Up * Rand(0.0, 100.0), Storm(), 6.0, Rand(0.14, 0.26), 0.22);
		}
		for (int32 Index = 0; Index < 3; ++Index)
		{
			S.Fx.Bolt(S.Feet + FVector(Rand(200.0), Rand(200.0), 1300.0), S.Feet + FVector(Rand(100.0), Rand(100.0), 0.0), Storm(), 13.0, 0.22, 0.13);
		}
		S.Fx.Shock({ S.Feet, S.R * 1.5, Storm(), 1.6, 0.42, true });
		S.Fx.Burst(TEXT("bolt_spark"), Above(S.Feet, 20.0), Up, Storm());
		S.Fx.Burst(TEXT("debris"), S.Feet, Up, Rubble(), 1.0, 80.0);
		S.Fx.Flash(Above(S.Feet, 100.0), Storm(), 6.5, S.R * 2.4, 0.32);
	}

	/** Um raio do céu, com galhos. */
	void CastSkyBolt(const FScene& S)
	{
		const FVector At = S.To;
		const FVector Top = At + FVector(Rand(300.0), Rand(300.0), 2400.0);
		S.Fx.Bolt(Top, At, Storm(), 34.0, 0.30, 0.11);
		S.Fx.Bolt(Top + FVector(60.0, 30.0, 0.0), At, MindEffects::Color(0.9, 0.85, 1.0), 15.0, 0.22, 0.13);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FVector Knot = FMath::Lerp(Top, At, Rand(0.35, 0.8));
			S.Fx.Bolt(Knot, Knot + FVector(Rand(400.0), Rand(400.0), Rand(-500.0, -100.0)), Storm(), 8.0, 0.20, 0.22);
		}
		for (int32 Index = 0; Index < 6; ++Index)
		{
			S.Fx.Bolt(Above(At, 20.0), At + Around(Tau * Index / 6.0) * S.R * Rand(0.8, 1.2), Storm(), 5.5, 0.26, 0.24);
		}
		S.Fx.Sigil({ EStyle::Storm, At, S.R * 1.15, Storm(), 0.95, 0.08, 2.0 });
		S.Fx.Mark(EMindMark::Storm, At, S.R * 1.15, Storm(), 3.4, 0.12);
		S.Fx.Pillar({ At, S.R * 0.30, 2400.0, Storm(), 0.30, 0.9, -3.0, 0.02 });
		S.Fx.Shock({ At, S.R * 1.9, Storm(), 1.8, 0.42, true });
		S.Fx.Burst(TEXT("bolt_spark"), Above(At, 20.0), Up, Storm());
		S.Fx.Burst(TEXT("debris"), At, Up, Rubble(), 1.0, 70.0);
		S.Fx.Burst(TEXT("shade"), Above(At, 40.0), Up, Storm(), 0.6, 60.0);
		MindEffects::Flare(S.Fx, Above(At, 50.0), White, 500.0, 0.18);
		S.Fx.Flash(Above(At, 200.0), FMath::Lerp(Storm(), White, 0.3f), 15.0, 1600.0, 0.32);
	}

	/** O mago vira raio: um vulto fica onde ele estava e outro o recebe do outro lado. */
	void CastStep(const FScene& S)
	{
		const FVector Way = (S.To - S.From).GetSafeNormal();
		for (int32 Index = 0; Index < 3; ++Index)
		{
			S.Fx.Bolt(Above(S.From, 50.0 + 50.0 * Index), Above(S.To, 50.0 + 50.0 * Index), Storm(), 12.0 - 2.0 * Index, 0.30, 0.10);
			S.Fx.Sigil({ EStyle::Storm, FMath::Lerp(S.From, S.To, (Index + 0.5) / 3.0), 150.0, Storm(), 0.55, 0.30, 3.0 });
		}
		for (const FVector& End : { S.From, S.To })
		{
			S.Fx.Shock({ Above(End, 100.0), 140.0, Storm(), 2.0, 0.3 });
			S.Fx.Burst(TEXT("raven"), Above(End, 100.0), Way + Up * 0.55, Storm(), 0.7, 40.0);
			S.Fx.Burst(TEXT("bolt_spark"), Above(End, 100.0), Up, Storm(), 0.8);
			S.Fx.Flash(Above(End, 100.0), Storm(), 6.0, 700.0, 0.3);
		}
		FTransform There = S.Hero.Parts[0]->GetComponentTransform();
		S.Fx.Ghost(S.Hero.Parts, Storm(), 0.5);
		There.AddToTranslation(S.To - S.From);
		S.Fx.Ghost(S.Hero.Parts, Storm(), 0.35, There);
	}

	/** O caminho do passo descarrega. */
	void BurstStep(const FScene& S)
	{
		for (int32 Index = 0; Index < 5; ++Index)
		{
			S.Fx.Bolt(S.To, S.To + FVector(Rand(170.0), Rand(170.0), Rand(60.0, 340.0)), Storm(), 6.5, 0.2, 0.22);
		}
		S.Fx.Mark(EMindMark::Storm, S.To, 170.0, Storm(), 2.6, 0.12);
		S.Fx.Shock({ S.To, 230.0, Storm(), 1.2, 0.32, true });
		S.Fx.Burst(TEXT("bolt_spark"), Above(S.To, 30.0), Up, Storm(), 0.9);
		S.Fx.Flash(Above(S.To, 80.0), Storm(), 6.0, 600.0, 0.22);
	}

	void LeapBolt(const FScene& S) { S.Fx.Bolt(S.From, S.To, Storm(), 7.0, 0.16, 0.20); }
	void StrikeCaged(const FScene& S) { S.Fx.Bolt(S.From, S.To, Storm(), 10.0, 0.18, 0.14); }

	/** A mão do abismo se fecha. */
	void CrushAbyss(const FScene& S)
	{
		const FVector Palm = Above(S.To, 160.0);
		S.Fx.Shock({ Palm, S.R * 0.9, Storm(), 2.6, 0.42 });
		S.Fx.Shock({ S.To, S.R * 1.7, Storm(), 2.0, 0.5, true });
		for (int32 Index = 0; Index < 2; ++Index)
		{
			S.Fx.Burst(TEXT("shade"), Palm, Up, Storm(), 1.0, 100.0);
		}
		S.Fx.Burst(TEXT("raven"), Above(S.To, 200.0), Up, Storm(), 1.0, 80.0);
		S.Fx.Burst(TEXT("feather"), Above(S.To, 200.0), Up, Plume(), 1.0, 100.0);
		S.Fx.Burst(TEXT("bolt_spark"), Palm, Up, Storm());
		for (int32 Index = 0; Index < 5; ++Index)
		{
			S.Fx.Bolt(Above(S.To, 180.0), S.To + FVector(Rand(300.0), Rand(300.0), Rand(0.0, 400.0)), Storm(), 8.0, 0.24, 0.22);
		}
		MindEffects::Flare(S.Fx, Above(S.To, 170.0), Storm(), 500.0, 0.2);
		S.Fx.Flash(Above(S.To, 200.0), Storm(), 12.0, S.R * 4.0, 0.45);
	}

	// --- magias em curso ----------------------------------------------------------------------------

	using FShown = FMindSpellShown;

	// lâmina de luar: uma lua deitada que voa com as duas pontas riscando o ar
	void MoveBlade(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FMindSpell& Spell = *Shown.Spell;
		const double Size = 0.95 * (0.45 + 0.55 * FMath::Min(Spell.Age / 0.10, 1.0));
		const FQuat Turn = Turned(FVector::ZAxisVector, FMath::DegreesToRadians(MindMath::YawOf(Spell.Direction) + 90.0)) * Turned(FVector::YAxisVector, FMath::DegreesToRadians(Spell.Attack->CrescentTilt)) * Turned(FVector::XAxisVector, UE_DOUBLE_HALF_PI);
		const FVector Horn = Turn.GetAxisX() * 92.0 * Size;
		Fx.Move(Shown.Pieces[0], FTransform(Turn, Spell.At, FVector(Size)));
		Fx.Move(Shown.Pieces[1], FTransform(Spell.At));
		Fx.Move(Shown.Pieces[2], FTransform(Spell.At + Horn));
		Fx.Move(Shown.Pieces[3], FTransform(Spell.At - Horn));
		if (Beats(Shown.Clock, 0.05))
		{
			Fx.Burst(TEXT("mote"), Spell.At, Up, Moon(), 0.16, 50.0);
		}
	}

	void MakeBlade(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FTransform At(Shown.Spell->At);
		Shown.Pieces = { Fx.HoldMesh(TEXT("mesh_moon"), TEXT("body_moon"), At, Moon()), Fx.HoldLamp(At.GetTranslation(), Moon(), 2.6, 600.0), Fx.HoldTail(Moon(), 16.0, 0.15), Fx.HoldTail(Moon(), 16.0, 0.15) };
	}

	// luas em órbita: o selo, a luz e, para cada lua, a malha e a cauda dela
	void MoveOrbit(UMindFx& Fx, const AMindHero& Hero, FShown& Shown)
	{
		const FMindSpell& Spell = *Shown.Spell;
		const FVector Feet = Hero.GetFeet();
		Fx.Move(Shown.Pieces[0], FTransform(Feet));
		Fx.Dim(Shown.Pieces[0], 0.55 * (1.0 - MindMath::SmoothStep(4.4, 5.0, Spell.Age)));
		Fx.Move(Shown.Pieces[1], FTransform(Above(Feet, 130.0)));
		for (int32 Index = 0; Index < Spell.Attack->Count; ++Index)
		{
			const FVector At = Hero.Mage().GetMoon(Spell, Index);
			const double Turn = Tau * Index / Spell.Attack->Count + Spell.Age * 4.6;
			const FQuat Roll = Turned(FVector::ZAxisVector, Turn - UE_DOUBLE_HALF_PI) * Turned(FVector::YAxisVector, -(Spell.Age * 7.0 + Index)) * Turned(FVector::XAxisVector, UE_DOUBLE_HALF_PI);
			Fx.Move(Shown.Pieces[2 + Index * 2], FTransform(Roll, At, FVector(0.36)));
			Fx.Move(Shown.Pieces[3 + Index * 2], FTransform(At));
		}
	}

	void MakeOrbit(UMindFx& Fx, const AMindHero& Hero, FShown& Shown)
	{
		const FVector Feet = Hero.GetFeet();
		Shown.Pieces = { Fx.HoldSigil({ EStyle::Moon, Feet, 270.0, Moon(), 0.0, 0.3, 0.9, false, 0.55 }), Fx.HoldLamp(Feet, Moon(), 1.7, 600.0) };
		for (int32 Index = 0; Index < Shown.Spell->Attack->Count; ++Index)
		{
			Shown.Pieces.Add(Fx.HoldMesh(TEXT("mesh_moon"), TEXT("body_moon"), FTransform(Feet), Moon()));
			Shown.Pieces.Add(Fx.HoldTail(Moon(), 13.0, 0.30));
		}
	}

	void EndOrbit(UMindFx& Fx, const AMindHero& Hero, FShown& Shown)
	{
		for (int32 Index = 0; Index < Shown.Spell->Attack->Count; ++Index)
		{
			Fx.Burst(TEXT("mote"), Hero.Mage().GetMoon(*Shown.Spell, Index), Up, Moon(), 0.4, 20.0);
		}
	}

	/** A rosácea se abre no alto: é dela que os cacos se soltam. */
	void MakeGlassRain(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FVector At = Shown.Spell->Goal;
		const double R = Shown.Spell->Attack->Radius;
		Fx.Sigil({ EStyle::Moon, At, R, Moon(), 2.6, 0.25, 0.5 });
		Fx.Shock({ Above(At, 900.0), R * 1.1, Moon(), 1.0, 0.6, true });
		Fx.Flash(Above(At, 600.0), Moon(), 3.0, 1200.0, 2.0);
	}

	// sol negro: pequeno enquanto voa, inteiro quando para e começa a puxar
	void MoveSun(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FMindSpell& Spell = *Shown.Spell;
		const double Growth = Spell.bTurned ? FMath::Lerp(0.35, 1.0, FMath::Min(Spell.Age / 0.16, 1.0)) : 0.35;
		const double Half = FMath::Max(340.0 * Growth * (1.0 + 0.035 * FMath::Sin(Spell.Age * 31.0)), 110.0);
		Fx.Move(Shown.Pieces[0], FTransform(Spell.At));
		Fx.Form(Shown.Pieces[0], FVector4f(Half, 0.24f, Spell.bTurned ? 1.0f : 0.5f, 1.0f));
		Fx.Move(Shown.Pieces[1], FTransform(Spell.At));
		if (Spell.bTurned && Shown.Pieces.Num() == 2)
		{
			const double R = Spell.Attack->Radius;
			Fx.Sigil({ EStyle::Moon, Spell.Goal, R, Moon(), 1.75, 0.22, 2.2 });
			Shown.Pieces.Add(Fx.Stream(TEXT("suck"), Spell.At, Moon(), 1.0, R * 0.75));
		}
	}

	void MakeSun(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FVector At = Shown.Spell->At;
		Shown.Pieces = { Fx.HoldMesh(TEXT("mesh_quad"), TEXT("sun"), FTransform(At), Moon(), FVector4f(110.0f, 0.24f, 0.5f, 1.0f)), Fx.HoldLamp(At, Moon(), 3.0, 900.0) };
	}

	// agulhas e lança: a mesma malha, com a ponta para onde voa
	FTransform GetLance(const FMindSpell& Spell, double Size) { return FTransform(FRotationMatrix::MakeFromZ(Spell.Direction).ToQuat() * Turned(FVector::ZAxisVector, -Spell.Age * 16.0), Spell.At, FVector(Size)); }

	void MoveNeedle(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		Fx.Move(Shown.Pieces[0], GetLance(*Shown.Spell, 0.20));
		Fx.Move(Shown.Pieces[1], FTransform(Shown.Spell->At));
	}

	void MakeNeedle(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		Shown.Pieces = { Fx.HoldMesh(TEXT("mesh_lance"), TEXT("body_lance"), GetLance(*Shown.Spell, 0.20), Blood()), Fx.HoldTail(Blood(), 5.5, 0.15) };
		Fx.Sprite({ TEXT("flare"), Shown.Spell->From, Blood(), 20.0, 55.0, 0.08 });
	}

	/** Uma fileira de espinhos rasga o chão, mais larga no meio. */
	void MakeThorns(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		constexpr int32 Count = 34;
		const FMindSpell& Spell = *Shown.Spell;
		const FVector Way = Spell.Direction;
		const FVector Side = FVector::CrossProduct(Up, Way);
		const FVector From = Spell.Feet + Way * 120.0;
		const double Reach = Spell.Attack->Reach;
		TArray<FMindCopy> Thorns;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double Along = (Index + Rand(0.0, 0.6)) / Count;
			const double Wide = FMath::Lerp(35.0, 115.0, FMath::Sin(Along * UE_DOUBLE_PI * 0.8 + 0.3));
			const FVector At = From + Way * Along * Reach + Side * Rand(Wide);
			Thorns.Add(MakeThorn(FVector(At.X, At.Y, FMath::Max(Fx.GetFloor(At), From.Z - 60.0)), Way * Rand(0.1, 0.5) + Side * Rand(0.35), Rand(0.55, 1.05) * FMath::Lerp(0.8, 1.15, Along), Along * 0.62));
		}
		SproutThorns(Fx, Thorns, 0.48, 0.55);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FVector At = From + Way * Reach * (Index + 0.5) / 4.0;
			Fx.Mark(EMindMark::Cracks, At, 150.0, Blood(), 2.2, 0.12);
			Fx.Burst(TEXT("blood"), Above(At, 30.0), Up, Gore(), 0.7);
		}
		Fx.Burst(TEXT("petal"), Above(From + Way * Reach * 0.5, 100.0), Up, Petal(), 1.0, 180.0);
		Fx.Flash(Above(From + Way * Reach * 0.4, 100.0), Blood(), 5.0, Reach * 1.1, 0.5);
	}

	// valsa: seis luas de sangue em roda, cada uma com a sua cauda
	constexpr int32 WaltzBlades = 6;

	FVector GetWaltz(const AMindHero& Hero, const FMindSpell& Spell, int32 Index, double& Angle)
	{
		Angle = Tau * Index / WaltzBlades - Spell.Age * 9.5;
		return Above(Hero.GetFeet(), 100.0 + 12.0 * FMath::Sin(Angle * 2.0)) + Around(Angle) * FMath::Max(UMindMage::GetWaltzRadius(Spell), 60.0);
	}

	void MoveWaltz(UMindFx& Fx, const AMindHero& Hero, FShown& Shown)
	{
		const FMindSpell& Spell = *Shown.Spell;
		for (int32 Index = 0; Index < WaltzBlades; ++Index)
		{
			double Angle;
			const FVector At = GetWaltz(Hero, Spell, Index, Angle);
			const FQuat Turn = Turned(FVector::ZAxisVector, Angle) * Turned(FVector::XAxisVector, -0.12) * Turned(FVector::ZAxisVector, Spell.Age * 22.0);
			Fx.Move(Shown.Pieces[Index * 2], FTransform(Turn, At, FVector(0.62)));
			Fx.Move(Shown.Pieces[Index * 2 + 1], FTransform(At));
		}
		if (Beats(Shown.Clock, 0.09))
		{
			Fx.Burst(TEXT("petal"), Above(Hero.GetFeet(), 100.0), Up, Petal(), 0.3, FMath::Max(UMindMage::GetWaltzRadius(Spell), 60.0) * 0.8);
		}
	}

	void MakeWaltz(UMindFx& Fx, const AMindHero& Hero, FShown& Shown)
	{
		for (int32 Index = 0; Index < WaltzBlades; ++Index)
		{
			Shown.Pieces.Add(Fx.HoldMesh(TEXT("mesh_moon"), TEXT("body_moon"), FTransform(Hero.GetChest()), Blood()));
			Shown.Pieces.Add(Fx.HoldTail(Blood(), 20.0, 0.20));
		}
		Fx.Sigil({ EStyle::Rose, Hero.GetFeet(), 490.0, Blood(), 1.0, 0.32, -2.4 });
		Fx.Burst(TEXT("petal"), Hero.GetChest(), Up, Petal(), 1.0, 100.0);
		Fx.Flash(Hero.GetChest(), Blood(), 5.5, 900.0, 0.8);
	}

	void EndWaltz(UMindFx& Fx, const AMindHero& Hero, FShown& Shown)
	{
		for (int32 Index = 0; Index < WaltzBlades; ++Index)
		{
			double Angle;
			Fx.Burst(TEXT("blood"), GetWaltz(Hero, *Shown.Spell, Index, Angle), Up, Gore(), 0.35);
		}
	}

	void MakeChainField(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FVector At = Shown.Spell->Goal;
		const double R = Shown.Spell->Attack->Radius;
		Fx.Sigil({ EStyle::Rose, At, R, Blood(), 2.7, 0.22, 0.35 });
		Fx.Shock({ At, R, Blood(), 0.9, 0.45, true });
		Fx.Flash(Above(At, 150.0), Blood(), 4.0, R * 1.6, 1.0);
	}

	void MoveLance(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FMindSpell& Spell = *Shown.Spell;
		Fx.Move(Shown.Pieces[0], GetLance(Spell, 0.7 + 0.65 * FMath::Min(Spell.Age / 0.12, 1.0)));
		Fx.Move(Shown.Pieces[1], FTransform(Spell.At));
		Fx.Move(Shown.Pieces[2], FTransform(Spell.At));
		// um fio mais claro dá voltas em torno do caminho
		Fx.Move(Shown.Pieces[3], FTransform(Spell.At + Turned(Spell.Direction, -Spell.Age * 24.0).RotateVector(Up * 30.0)));
		if (Beats(Shown.Clock, 0.04))
		{
			Fx.Burst(TEXT("blood"), Spell.At, -Spell.Direction, Gore(), 0.28);
		}
	}

	void MakeLance(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FMindSpell& Spell = *Shown.Spell;
		Shown.Pieces = { Fx.HoldMesh(TEXT("mesh_lance"), TEXT("body_lance"), GetLance(Spell, 0.7), Blood()), Fx.HoldLamp(Spell.At, Blood(), 4.5, 800.0), Fx.HoldTail(Blood(), 34.0, 0.27), Fx.HoldTail(MindEffects::Color(1.0, 0.5, 0.55), 9.0, 0.33) };
		Fx.Shock({ Spell.At, 150.0, Blood(), 1.6, 0.3 });
		Fx.Burst(TEXT("blood"), Spell.At, Spell.Direction, Gore());
	}

	// gaiola: metade das barras sobe do chão e metade fecha no alto; juntas desenham a cúpula
	constexpr int32 CageBars = 10;

	void MoveCage(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FMindSpell& Spell = *Shown.Spell;
		const FVector At = Spell.Goal;
		const double R = Spell.Attack->Radius * Settle(Spell.Age, 0.25, 3.0);
		Fx.Dim(Shown.Pieces[0], (2.2 + 1.8 * FMath::Abs(FMath::Sin(Spell.Age * 23.0))) / 4.0);
		for (int32 Index = 0; Index < CageBars; ++Index)
		{
			const FVector Way = Around(Tau * Index / CageBars + Spell.Age * 0.7);
			const FVector Shoulder = At + (Way * 0.80 + Up * 0.70) * R;
			const bool bLow = Index % 2 == 0;
			Fx.Stretch(Shown.Pieces[1 + Index], bLow ? At + Way * R : Shoulder, bLow ? Shoulder : Above(At, R * 1.02));
		}
		if (Beats(Shown.Clock, 0.10))
		{
			const double Angle = Rand(0.0, Tau);
			Fx.Bolt(At + (Around(Angle) * 0.80 + Up * 0.70) * R, At + Around(Angle + 0.6) * R, Storm(), 5.0, 0.14, 0.20);
		}
	}

	void MakeCage(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FVector At = Shown.Spell->Goal;
		const double R = Shown.Spell->Attack->Radius;
		Shown.Pieces = { Fx.HoldLamp(Above(At, 200.0), Storm(), 4.0, R * 2.4) };
		for (int32 Index = 0; Index < CageBars; ++Index)
		{
			Shown.Pieces.Add(Fx.HoldBolt(At, Above(At, 10.0), Storm(), 6.0, 0.17));
		}
		Fx.Sigil({ EStyle::Storm, At, R * 1.05, Storm(), 3.5, 0.22, 0.8 });
		Fx.Shock({ At, R * 1.25, Storm(), 1.4, 0.45, true });
		Fx.Mark(EMindMark::Storm, At, R, Storm(), 4.2, 0.12);
		Fx.Flash(Above(At, 100.0), Storm(), 8.0, R * 2.0, 0.35);
	}

	void MoveAbyss(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FMindSpell& Spell = *Shown.Spell;
		const double Grip = MindMath::SmoothStep(0.44, 0.64, Spell.Age);
		const double Sink = MindMath::SmoothStep(1.0, 1.35, Spell.Age);
		Fx.Hand(Spell.Goal, Shown.Yaw, Storm(), Settle(Spell.Age, 0.30, 3.0) * (1.0 - 0.35 * Sink) - 0.08 * Grip, Grip, 1.0 - Sink);
	}

	void MakeAbyss(UMindFx& Fx, const AMindHero&, FShown& Shown)
	{
		const FVector At = Shown.Spell->Goal;
		const double R = Shown.Spell->Attack->Radius;
		Shown.Pieces = { Fx.HoldLamp(Above(At, 240.0), Storm(), 4.0, R * 3.2), Fx.Stream(TEXT("shade"), Above(At, 60.0), Storm(), 0.8, 90.0) };
		Fx.Sigil({ EStyle::Storm, At, R * 1.25, Storm(), 1.6, 0.18, 1.6 });
		Fx.Mark(EMindMark::Cracks, At, R * 1.1, Storm(), 2.6, 0.12);
		for (int32 Index = 0; Index < 2; ++Index)
		{
			Fx.Burst(TEXT("shade"), Above(At, 40.0), Up, Storm(), 1.0, R * 0.6);
		}
		Fx.Burst(TEXT("debris"), At, Up, Rubble(), 1.0, 100.0);
	}

	/** Como uma magia nasce, segue as regras e acaba. */
	struct FArt
	{
		using FStep = void (*)(UMindFx&, const AMindHero&, FMindSpellShown&);
		FStep Make = nullptr;
		FStep Move = nullptr;
		FStep End = nullptr;
		/** Segundos até as peças sumirem depois do fim. */
		double Fade = 0.0;
	};

	const FArt* FindArt(FName Spell)
	{
		static const TMap<FName, FArt> Arts = {
			{ TEXT("lua"), { &MakeBlade, &MoveBlade, nullptr, 0.12 } },
			{ TEXT("orbita"), { &MakeOrbit, &MoveOrbit, &EndOrbit, 0.20 } },
			{ TEXT("vitrais"), { &MakeGlassRain } },
			{ TEXT("eclipse"), { &MakeSun, &MoveSun } },
			{ TEXT("agulhas"), { &MakeNeedle, &MoveNeedle, nullptr, 0.08 } },
			{ TEXT("agulha"), { &MakeNeedle, &MoveNeedle, nullptr, 0.08 } },
			{ TEXT("espinhal"), { &MakeThorns } },
			{ TEXT("valsa"), { &MakeWaltz, &MoveWaltz, &EndWaltz, 0.12 } },
			{ TEXT("correntes"), { &MakeChainField } },
			{ TEXT("lanca"), { &MakeLance, &MoveLance } },
			{ TEXT("gaiola"), { &MakeCage, &MoveCage, nullptr, 0.20 } },
			{ TEXT("abismo"), { &MakeAbyss, &MoveAbyss, nullptr, 0.25 } }
		};
		return Arts.Find(Spell);
	}

	using FDraw = void (*)(const FScene&);

	FDraw FindDraw(EMindSpellBeat Beat, FName Spell)
	{
		static const TMap<TPair<EMindSpellBeat, FName>, FDraw> Draws = {
			{ { EMindSpellBeat::Cast, TEXT("plenilunio") }, &CastPlenilune },
			{ { EMindSpellBeat::Cast, TEXT("minguante") }, &CastWaning },
			{ { EMindSpellBeat::Fall, TEXT("colunas") }, &DropColumn },
			{ { EMindSpellBeat::Fall, TEXT("vitrais") }, &ShatterGlass },
			{ { EMindSpellBeat::Burst, TEXT("eclipse") }, &BurstSun },
			{ { EMindSpellBeat::Cast, TEXT("chicote") }, &CastWhip },
			{ { EMindSpellBeat::Cast, TEXT("rosa") }, &CastRose },
			{ { EMindSpellBeat::Cast, TEXT("empalar") }, &CastImpale },
			{ { EMindSpellBeat::Burst, TEXT("lanca") }, &BurstLance },
			{ { EMindSpellBeat::Cast, TEXT("garra") }, &CastClaw },
			{ { EMindSpellBeat::Leap, TEXT("garra") }, &LeapBolt },
			{ { EMindSpellBeat::Leap, TEXT("arco") }, &LeapBolt },
			{ { EMindSpellBeat::Cast, TEXT("palma") }, &CastPalm },
			{ { EMindSpellBeat::Cast, TEXT("investida") }, &CastPalm },
			{ { EMindSpellBeat::Cast, TEXT("trovao") }, &CastThunder },
			{ { EMindSpellBeat::Cast, TEXT("raio") }, &CastSkyBolt },
			{ { EMindSpellBeat::Step, TEXT("passo") }, &CastStep },
			{ { EMindSpellBeat::Fall, TEXT("passo") }, &BurstStep },
			{ { EMindSpellBeat::Leap, TEXT("gaiola") }, &StrikeCaged },
			{ { EMindSpellBeat::Burst, TEXT("abismo") }, &CrushAbyss }
		};
		const FDraw* Draw = Draws.Find({ Beat, Spell });
		return Draw ? *Draw : nullptr;
	}

	EStyle GetStyle(FName Focus)
	{
		return Focus == MindFocus::Staff ? EStyle::Moon : Focus == MindFocus::Ring ? EStyle::Rose : EStyle::Storm;
	}
}

void FMindMageView::WindUp(UMindFx& Fx, const AMindHero& Hero, const FMindAttack& Attack) const
{
	const FLinearColor& Tint = Hero.GetWeapon().Color;
	const FVector Focus = Hero.GetFocusPoint();
	const double Left = Attack.Duration * Attack.HitFraction;
	const bool bGreat = Attack.Cooldown > 0.0f;
	if (bGreat)
	{
		Fx.Sigil({ GetStyle(Hero.GetWeapon().Id), Hero.GetFeet(), 135.0, Tint, Left + 0.55, FMath::Max(Left, 0.12), 1.4 });
	}
	MindEffects::Flare(Fx, Focus, Tint, bGreat ? 110.0 : 70.0, FMath::Max(Left, 0.12));
	Fx.Flash(Focus, Tint, 2.4, 450.0, Left + 0.15);
}

void FMindMageView::Handle(UMindFx& Fx, const AMindHero& Hero, EMindSpellBeat Beat, const FMindAttack& Attack, const FVector& From, const FVector& To) const
{
	if (const FDraw Draw = FindDraw(Beat, Attack.Spell))
	{
		Draw({ Fx, Hero, Attack, From, To, Attack.Radius, Hero.GetFeet(), Hero.GetActorForwardVector(), Hero.GetActorRotation().Yaw });
	}
}

void FMindMageView::Update(UMindFx& Fx, const AMindHero& Hero)
{
	ShowSpells(Fx, Hero);
	ShowGlass(Fx, Hero);
	ShowChains(Fx, Hero);
	ShowChannel(Fx, Hero);
}

void FMindMageView::ShowSpells(UMindFx& Fx, const AMindHero& Hero)
{
	const double Delta = Fx.GetWorld()->GetDeltaSeconds();
	for (FMindSpellShown& Shown : Spells)
	{
		Shown.bSeen = false;
	}
	for (const TSharedRef<FMindSpell>& Spell : Hero.Mage().GetLive())
	{
		const FArt* Art = FindArt(Spell->Attack->Spell);
		if (!Art)
		{
			continue;
		}
		FMindSpellShown* Shown = Spells.FindByPredicate([&](const FMindSpellShown& Other) { return Other.Spell == Spell; });
		if (!Shown)
		{
			Shown = &Spells.Emplace_GetRef(Spell);
			Shown->Yaw = Hero.GetActorRotation().Yaw;
			Art->Make(Fx, Hero, *Shown);
		}
		Shown->bSeen = true;
		Shown->Clock -= Delta;
		if (Art->Move)
		{
			Art->Move(Fx, Hero, *Shown);
		}
	}
	for (int32 Index = Spells.Num() - 1; Index >= 0; --Index)
	{
		FMindSpellShown& Shown = Spells[Index];
		if (Shown.bSeen)
		{
			continue;
		}
		const FArt& Art = *FindArt(Shown.Spell->Attack->Spell);
		if (Art.End)
		{
			Art.End(Fx, Hero, Shown);
		}
		for (FMindFxHandle& Piece : Shown.Pieces)
		{
			Fx.Release(Piece, Art.Fade);
		}
		Spells.RemoveAt(Index);
	}
}

/** Os cacos descem inclinados, cada um do seu canto da rosácea. */
void FMindMageView::ShowGlass(UMindFx& Fx, const AMindHero& Hero)
{
	TSet<int32> Falling;
	for (const FMindSpellShown& Shown : Spells)
	{
		for (const FMindShard& Shard : Shown.Spell->Shards)
		{
			FMindFxHandle* Tail = Glass.Find(Shard.Id);
			if (!Tail)
			{
				Tail = &Glass.Add(Shard.Id, Fx.HoldTail(GetPane(Shard.At), 10.0, 0.14));
			}
			FRandomStream Own(Shard.Id);
			const FVector Slant(Own.FRandRange(-160.0, 160.0), Own.FRandRange(-160.0, 160.0), 900.0);
			Fx.Move(*Tail, FTransform(Shard.At + Slant * FMath::Clamp(Shard.Left / FMindShard::FallTime, 0.0, 1.0)));
			Falling.Add(Shard.Id);
		}
	}
	for (auto It = Glass.CreateIterator(); It; ++It)
	{
		if (!Falling.Contains(It.Key()))
		{
			Fx.Release(It.Value());
			It.RemoveCurrent();
		}
	}
}

/** Quatro correntes brotam em volta de cada preso e se cravam nele. */
void FMindMageView::ShowChains(UMindFx& Fx, const AMindHero& Hero)
{
	constexpr int32 Chains = 4;
	constexpr int32 Links = 8;
	/** Comprimento de um elo da malha, em cm, e quanto um entra no outro. */
	constexpr double LinkLength = 15.0;
	constexpr double Overlap = 0.92;

	for (FBound& One : Bound)
	{
		One.bSeen = false;
	}
	for (const FMindSpellShown& Shown : Spells)
	{
		const FMindSpell& Spell = *Shown.Spell;
		if (Spell.Attack->Spell != TEXT("correntes"))
		{
			continue;
		}
		for (const TWeakObjectPtr<UMindTarget>& Caught : Spell.Struck)
		{
			const UMindTarget* Target = Caught.Get();
			if (!Target)
			{
				continue;
			}
			FBound* One = Bound.FindByPredicate([&](const FBound& Other) { return Other.Target == Caught; });
			const bool bNew = !One;
			if (bNew)
			{
				One = &Bound.Add_GetRef({ Caught, {}, Rand(0.0, Tau) });
				Fx.Mark(EMindMark::Cracks, Target->GetFeet(), 130.0, Blood(), 2.6, 0.12);
				Fx.Burst(TEXT("blood"), Target->GetCenter(), Up, Gore(), 0.7);
				if (AMindEnemy* Enemy = Cast<AMindEnemy>(Target->GetOwner()))
				{
					Enemy->SetAura(MindEffects::Color(1.0, 0.06, 0.12, 0.75));
				}
			}
			One->bSeen = true;

			// saem do chão em volta e chegam ao corpo num instante; depois tremem, esticadas
			const FVector Feet = Target->GetFeet();
			const double Reach = Settle(Spell.Age, 0.16, 2.0);
			const double Tense = 3.0 * FMath::Sin(Spell.Age * 47.0);
			TArray<FTransform> Places;
			for (int32 Chain = 0; Chain < Chains; ++Chain)
			{
				const FVector Out = Around(One->Turn + Tau * Chain / Chains);
				const FVector From = Feet + Out * (Target->Shape.Radius + 115.0);
				const FVector Way = Target->GetCenter() + (Out + Up * 0.25 * (Chain % 2)) * Target->Shape.Skin - From;
				const FQuat Straight = FRotationMatrix::MakeFromZX(Way, FVector::CrossProduct(Way, Up)).ToQuat();
				const double Size = Way.Size() / Links / LinkLength * Overlap;
				for (int32 Link = 0; Link < Links; ++Link)
				{
					const double Along = (Link + 0.5) / Links * Reach;
					const FVector At = From + Way * Along + Up * (Tense * FMath::Sin(Link * 1.7) - 20.0 * FMath::Sin(Along * UE_DOUBLE_PI));
					Places.Add(FTransform(Link % 2 ? Straight * Turned(FVector::ZAxisVector, UE_DOUBLE_HALF_PI) : Straight, At, FVector(Size)));
				}
			}
			if (bNew)
			{
				TArray<FMindCopy> Copies;
				for (int32 Index = 0; Index < Places.Num(); ++Index)
				{
					Copies.Add({ Places[Index], 0.0f, static_cast<float>(Index % Links) / Links });
				}
				One->Links = Fx.HoldSwarm(TEXT("mesh_link"), TEXT("body_link"), Copies, Blood());
			}
			else
			{
				Fx.MoveSwarm(One->Links, Places);
			}
		}
	}
	for (int32 Index = Bound.Num() - 1; Index >= 0; --Index)
	{
		FBound& One = Bound[Index];
		if (One.bSeen)
		{
			continue;
		}
		Fx.Release(One.Links, 0.25);
		// no original o contorno vermelho ficava em quem sobrevivia
		if (AMindEnemy* Enemy = One.Target.IsValid() ? Cast<AMindEnemy>(One.Target->GetOwner()) : nullptr)
		{
			Enemy->SetAura(FLinearColor::Transparent);
		}
		Bound.RemoveAt(Index);
	}
}

/** O raio de luar, o arco elétrico e a luz das agulhas, enquanto o botão está preso. */
void FMindMageView::ShowChannel(UMindFx& Fx, const AMindHero& Hero)
{
	const UMindMage& Mage = Hero.Mage();
	const FMindAttack* Now = Mage.IsChanneling() ? &Hero.GetWeapon().Channel.GetValue() : nullptr;
	const FVector From = Hero.GetFocusPoint();
	const bool bRay = Now && Now->Spell == TEXT("luar");
	const bool bArc = Now && Now->Spell == TEXT("arco");
	if (Now != Channel)
	{
		for (FMindFxHandle& Piece : Held)
		{
			Fx.Release(Piece, 0.05);
		}
		Held.Reset();
		Channel = Now;
		HeldClock = 0.0;
		if (bRay)
		{
			Held = { Fx.HoldLamp(From, Moon(), 2.5, 500.0), Fx.HoldLamp(From, Moon(), 4.0, 600.0), Fx.HoldBeam(From, From + Up, Moon(), 4.5), Fx.HoldBeam(From, From + Up, Moon(), 17.0), Fx.HoldBolt(From, From + Up, Moon(), 5.0, 0.05) };
		}
		else if (bArc)
		{
			Held = { Fx.HoldLamp(From, Storm(), 3.0, 550.0), Fx.HoldLamp(From, Storm(), 4.0, 600.0), Fx.HoldBolt(From, From + Up, Storm(), 8.5, 0.15), Fx.HoldBolt(From, From + Up, MindEffects::Color(0.85, 0.75, 1.0), 4.5, 0.20) };
		}
		else if (Now)
		{
			Held = { Fx.HoldLamp(From, Blood(), 2.2, 450.0) };
		}
	}
	if (!Now)
	{
		return;
	}
	HeldClock -= Fx.GetWorld()->GetDeltaSeconds();
	Fx.Move(Held[0], FTransform(From));
	const FVector Aim = Mage.GetAimPoint();
	const FVector Way = (Aim - From).GetSafeNormal();
	if (bRay)
	{
		// atravessa quem está na mira
		const FVector To = Mage.GetPrey() ? Aim + Way * 120.0 : Aim;
		const double Pulse = 1.0 + 0.18 * FMath::Sin(Mage.GetHoldTime() * 38.0);
		Fx.Move(Held[1], FTransform(Aim - Way * 30.0));
		Fx.Tune(Held[2], 1.0, 4.5 * Pulse);
		Fx.Tune(Held[3], 1.0, 17.0 * Pulse);
		for (int32 Index = 2; Index < 5; ++Index)
		{
			Fx.Stretch(Held[Index], From, To);
		}
		if (Beats(HeldClock, 0.07))
		{
			Fx.Burst(TEXT("mote"), Aim, -Way, Moon(), 0.25, 15.0);
			Fx.Sprite({ TEXT("flare"), From, Moon(), 50.0, 90.0, 0.09 });
		}
	}
	else if (bArc)
	{
		// sem ninguém ao alcance, a descarga se perde no ar
		const FVector To = Mage.GetPrey() ? Mage.GetPrey()->GetCenter() : From + (Aim - From).GetClampedToMaxSize(600.0) + FVector(Rand(50.0), Rand(50.0), Rand(40.0));
		Fx.Move(Held[1], FTransform(To));
		Fx.Dim(Held[1], Rand(0.5, 1.25));
		Fx.Stretch(Held[2], From, To);
		Fx.Stretch(Held[3], From, To);
		if (Beats(HeldClock, 0.08))
		{
			Fx.Burst(TEXT("bolt_spark"), To, (From - To).GetSafeNormal(), Storm(), 0.35);
		}
	}
}
