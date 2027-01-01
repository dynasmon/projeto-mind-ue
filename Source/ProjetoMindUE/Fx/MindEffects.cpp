#include "Fx/MindEffects.h"

#include "Core/MindOptions.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Fx/MindFx.h"

namespace MindEffects
{
	namespace
	{
		const FVector Up = FVector::UpVector;
		FVector Lifted(const FVector& Direction, double Rise) { return (Direction + Up * Rise).GetSafeNormal(); }
		FVector Above(const FVector& At, double Rise) { return At + Up * Rise; }
	}

	FLinearColor Color(double R, double G, double B, double A)
	{
		const auto Linear = [](double C) { return C <= 0.04045 ? C / 12.92 : FMath::Pow((C + 0.055) / 1.055, 2.4); };
		return FLinearColor(Linear(R), Linear(G), Linear(B), A);
	}

	FLinearColor Hex(const TCHAR* Code, double A)
	{
		return FLinearColor(FColor::FromHex(Code)).CopyWithNewOpacity(A);
	}

	void Impact(UMindFx& Fx, const FVector& At, const FVector& Direction, EMindHitKind Kind, bool bStraw, const FLinearColor* Magic)
	{
		const bool bStrong = Kind == EMindHitKind::Heavy || Kind == EMindHitKind::Starter;
		const bool bGun = Kind == EMindHitKind::Gun;
		const TMap<EMindHitKind, FLinearColor>& Colors = MindData::Rules().Fx.Colors;
		const FLinearColor* Own = Magic ? Magic : Colors.Find(Kind);
		const FLinearColor Tint = Own ? *Own : Colors[EMindHitKind::Normal];
		Fx.Sprite({ TEXT("impact"), At, Tint, 35.0, bStrong ? 190.0 : bGun ? 75.0 : 125.0, bStrong ? 0.16 : 0.12 });
		Fx.Sprite({ TEXT("flare"), At, Tint, bStrong ? 90.0 : 50.0, bStrong ? 240.0 : bGun ? 80.0 : 150.0, 0.14 });
		if (!bGun)
		{
			Fx.Sprite({ TEXT("ring"), At, Tint, 20.0, bStrong ? 210.0 : 130.0, 0.24, 1.4 });
		}
		Fx.Burst(TEXT("sparks"), At, Lifted(Direction, 0.45), FLinearColor::White, bStrong ? 1.0 : bGun ? 0.35 : 0.6);
		if (bStraw)
		{
			Fx.Burst(TEXT("straw"), At, Lifted(Direction, 0.7), Color(0.62, 0.47, 0.22), bStrong ? 1.0 : bGun ? 0.3 : 0.55);
			if (bStrong)
			{
				Fx.Burst(TEXT("smoke"), At, Up, Color(0.75, 0.68, 0.58), 0.7);
			}
		}
		Fx.Flash(At - Direction * 30.0, Tint, bStrong ? 5.0 : 2.5, bStrong ? 600.0 : 400.0, 0.16);
	}

	void Shot(UMindFx& Fx, const FVector& From, const FVector& To, const FVector* Normal)
	{
		const FLinearColor Trace = Hex(TEXT("ffe2a0"));
		Fx.Beam(From, To, Trace, 1.8, 0.085);
		Fx.Sprite({ TEXT("flare"), From, Hex(TEXT("ffc46a")), 35.0, 85.0, 0.055 });
		Fx.Sprite({ TEXT("impact"), From, Hex(TEXT("ffb050")), 18.0, 50.0, 0.050 });
		Fx.Flash(From, Hex(TEXT("ffb765")), 3.2, 550.0, 0.07);
		if (Normal)
		{
			const FVector At = To + *Normal * 3.0;
			Fx.Sprite({ TEXT("flare"), At, Trace, 20.0, 55.0, 0.09 });
			Fx.Burst(TEXT("sparks"), At, Lifted(*Normal, 0.2), Hex(TEXT("ffcf80")), 0.4);
		}
	}

	void Wound(UMindFx& Fx, const FVector& At, const FVector& Direction, const FVector& Ground, bool bStrong, double Amount)
	{
		if (!MindOptions::Get().bGameBlood)
		{
			Fx.Burst(TEXT("shade"), At, Direction, MindData::Rules().SpellFx.Shade, 0.35 * Amount, 10.0);
			return;
		}
		Fx.Burst(TEXT("blood"), At, Lifted(Direction, 0.45), Color(0.10, 0.004, 0.010), (bStrong ? 1.0 : 0.55) * Amount);
		if (bStrong)
		{
			Fx.Mark(EMindMark::Blood, Ground + Direction.GetSafeNormal2D() * FMath::FRandRange(40.0, 100.0), FMath::FRandRange(55.0, 95.0), Color(0.30, 0.01, 0.02), 7.0, 0.2);
		}
	}

	void GroundSlam(UMindFx& Fx, const FVector& At, const FLinearColor& Tint, double Power)
	{
		Fx.Sprite({ TEXT("ring"), Above(At, 5.0), Tint, 60.0, 500.0 * Power, 0.42, 1.6, true });
		Fx.Burst(TEXT("smoke"), Above(At, 15.0), Up, Color(0.6, 0.62, 0.68));
		Fx.Burst(TEXT("drops"), Above(At, 3.0), Up);
		Fx.Burst(TEXT("sparks"), Above(At, 10.0), Up, FLinearColor::White, 0.8);
		Fx.Flash(Above(At, 60.0), Tint, 4.0 * Power, 700.0, 0.22);
	}

	void Splash(UMindFx& Fx, const FVector& At, double Strength)
	{
		// anel bem mais fraco que o do original: aqui a própria água ondula (UMindWeather::Ripple)
		Fx.Sprite({ TEXT("ring"), Above(At, 2.0), Color(0.45, 0.55, 0.75, 0.10 + 0.12 * Strength), 15.0, 50.0 + 140.0 * Strength, 0.35, 1.3, true });
		Fx.Burst(TEXT("drops"), Above(At, 3.0), Up, FLinearColor::White, FMath::Clamp(Strength, 0.15, 1.0));
	}

	void AirRing(UMindFx& Fx, const FVector& At)
	{
		Fx.Sprite({ TEXT("ring"), At, Color(0.55, 0.75, 1.0, 0.8), 30.0, 190.0, 0.28, 1.2, true });
		Fx.Flash(At, Color(0.5, 0.7, 1.0), 1.6, 400.0, 0.2);
	}

	void Flare(UMindFx& Fx, const FVector& At, const FLinearColor& Tint, double Size, double Time)
	{
		Fx.Sprite({ TEXT("flare"), At, Tint, 0.3 * Size, Size, Time });
		Fx.Sprite({ TEXT("impact"), At, Tint, 20.0, 0.75 * Size, 0.85 * Time });
	}

	void DummyLanded(UMindFx& Fx, const FVector& At, double Force)
	{
		Fx.Burst(TEXT("smoke"), Above(At, 10.0), Up, Color(0.6, 0.62, 0.68), 0.7 * Force);
		Fx.Burst(TEXT("drops"), Above(At, 3.0), Up, FLinearColor::White, Force);
		Fx.Burst(TEXT("straw"), Above(At, 40.0), Up, Color(0.62, 0.47, 0.22), 0.5 * Force);
	}

	void DummyDied(UMindFx& Fx, const FVector& At)
	{
		Fx.Burst(TEXT("straw"), At, Up, Color(0.62, 0.47, 0.22));
		Fx.Burst(TEXT("straw"), Above(At, 30.0), Up, Color(0.52, 0.40, 0.20));
		Fx.Burst(TEXT("smoke"), At, Up, Color(0.75, 0.68, 0.58));
	}

	void DummyBack(UMindFx& Fx, const FVector& At)
	{
		Fx.Burst(TEXT("embers"), Above(At, 90.0), Up, Color(1.0, 0.6, 0.3));
		Fx.Flash(Above(At, 90.0), Color(1.0, 0.4, 0.15), 2.4, 450.0, 0.5);
	}

	void BodyFell(UMindFx& Fx, const FVector& At, double Force, bool bBig)
	{
		Fx.Burst(TEXT("smoke"), Above(At, 10.0), Up, Color(0.6, 0.62, 0.68), Force * (bBig ? 1.0 : 0.6));
		Fx.Burst(TEXT("drops"), Above(At, 3.0), Up, FLinearColor::White, Force);
		Fx.Sprite({ TEXT("ring"), Above(At, 4.0), Color(0.5, 0.6, 0.8, 0.5), 30.0, bBig ? 240.0 : 150.0, 0.35, 2.0, true });
	}

	void FadeToShade(UMindFx& Fx, const FVector& Chest, const FVector& Legs, double Tall)
	{
		// sai do corpo, onde ele caiu
		const FVector At = (Chest + Legs) / 2.0;
		const FLinearColor Shade = MindData::Rules().SpellFx.Shade;
		if (Tall > 160.0)
		{
			Fx.Burst(TEXT("shade"), Above(Chest, 0.10 * Tall), Up, Shade, 1.0, 0.26 * Tall);
			Fx.Burst(TEXT("shade"), Above(Legs, 0.06 * Tall), Up, Shade, 0.9, 0.22 * Tall);
		}
		else
		{
			// pouca: vários goblins caem juntos
			Fx.Burst(TEXT("miasma"), Above(At, 0.12 * Tall), Up, Shade, 0.6, 0.28 * Tall);
		}
		Fx.Burst(TEXT("mote"), Above(At, 0.15 * Tall), Up, Shade, 0.9, 0.35 * Tall);
		Fx.Flash(Above(At, 0.4 * Tall), Shade, 1.6, 2.6 * Tall, 1.0);
	}

	void Shockwave(UMindFx& Fx, const FVector& At, double Radius, double Time, const FLinearColor& Tint)
	{
		Fx.Shock({ At, Radius, Tint, 1.6, Time, true });
		Fx.Mark(EMindMark::Cracks, At, Radius * 0.42, Tint, 2.6, 0.12);
		Fx.Burst(TEXT("debris"), Above(At, 10.0), Up, Color(0.10, 0.10, 0.11), 1.0, 90.0);
		GroundSlam(Fx, At, Tint, 0.9);
	}

	void HexBurst(UMindFx& Fx, const FVector& At)
	{
		const FLinearColor Green = MindData::Rules().SpellFx.Hex;
		Fx.Burst(TEXT("miasma"), At, Up, Green, 0.55, 15.0);
		Fx.Burst(TEXT("lick"), At, Up, Green, 1.0, 25.0);
		Fx.Burst(TEXT("bolt_spark"), At, Up, Green, 0.7);
		Flare(Fx, At, Green, 110.0, 0.16);
		Fx.Flash(At, Green, 3.0, 500.0, 0.25);
	}

	void Plague(UMindFx& Fx, const FVector& At, double Radius, double Yaw)
	{
		const FLinearColor Green = MindData::Rules().SpellFx.Hex;
		Fx.Pillar({ At, Radius * 0.95, 300.0, Color(0.10, 0.42, 0.06), 0.70, 0.35, 2.4, 0.06 });
		Fx.Pillar({ At, Radius * 0.55, 400.0, Color(0.20, 0.72, 0.12), 0.48, 0.40, 3.6, 0.05 });
		Fx.Mark(EMindMark::Cracks, At, Radius * 1.15, Color(0.30, 0.95, 0.18), 2.4, 0.12);
		Fx.Haunt(At, Yaw, Radius / 100.0 * 4.0, Green, 0.95);
		Fx.Burst(TEXT("miasma"), Above(At, 25.0), Up, Green, 1.0, Radius * 0.7);
		Fx.Burst(TEXT("mote"), Above(At, 30.0), Up, Green, 1.0, Radius * 0.7);
		Fx.Flash(Above(At, 100.0), Green, 5.0, 700.0, 0.4);
	}

	void Scrape(UMindFx& Fx, const FVector& At, const FVector& Normal, const FVector& Along)
	{
		Fx.Burst(TEXT("sparks"), At + Normal * 3.0, (Along * 0.8 + Normal).GetSafeNormal(), FLinearColor::White, 0.7);
		Fx.Sprite({ TEXT("flare"), At + Normal * 4.0, Color(1.0, 0.78, 0.5), 15.0, 70.0, 0.09 });
		Fx.Flash(At + Normal * 25.0, Color(1.0, 0.7, 0.4), 1.4, 300.0, 0.12);
	}
}
