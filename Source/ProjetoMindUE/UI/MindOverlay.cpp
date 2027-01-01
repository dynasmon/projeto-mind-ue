#include "UI/MindOverlay.h"

#include "Combat/MindCombat.h"
#include "Combat/MindTarget.h"
#include "Core/MindMath.h"
#include "Core/MindOptions.h"
#include "Core/MindStage.h"
#include "Data/MindEnemyData.h"
#include "Enemies/MindEnemy.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Fx/MindEffects.h"
#include "GameFramework/PlayerController.h"
#include "Horde/MindHorde.h"
#include "Player/MindHero.h"
#include "SceneView.h"
#include "UI/MindInk.h"
#include "UI/MindPainter.h"

using namespace MindInk;

namespace
{
	constexpr double NumberTime = 0.75;
	constexpr double BarTime = 5.0;
	/** Quem acabou de chegar se apresenta por este tempo, mesmo na multidão. */
	constexpr double Introduction = 2.5;
	/** Folga da mira para mostrar o nome. */
	constexpr double AimSlack = 60.0;
	/** Os bonecos com mais vida que isto têm a barra maior. */
	constexpr int32 ToughDummy = 300;
}

// --- câmera -------------------------------------------------------------------------------------

FMindLens::FMindLens(const APlayerController& Player, double InPixels)
	: Pixels(InPixels)
{
	const ULocalPlayer* Local = Player.GetLocalPlayer();
	FSceneViewProjectionData Data;
	if (Local && Local->ViewportClient && Local->GetProjectionData(Local->ViewportClient->Viewport, Data))
	{
		Matrix = Data.ComputeViewProjectionMatrix();
		Area = Data.GetConstrainedViewRect();
		Eye = Data.ViewOrigin;
		bValid = true;
	}
}

bool FMindLens::Project(const FVector& Point, FVector2D& At) const
{
	if (!bValid || !FSceneView::ProjectWorldToScreen(Point, Area, Matrix, At))
	{
		return false;
	}
	At /= Pixels;
	return true;
}

// --- estado -------------------------------------------------------------------------------------

void FMindOverlay::Listen()
{
	Hero.Combat().OnHit.AddSPLambda(this, [this](const FMindHit& Hit)
	{
		FPlate& Plate = Plates.FindOrAdd(Hit.Target);
		Plate.Hold = BarTime;
		Plate.Hit = 1.0;
		if (!MindOptions::Get().bGameDamageNumbers)
		{
			return;
		}
		if (Numbers.Num() >= MindData::Rules().Overlay.MaxNumbers)
		{
			Numbers.RemoveAt(0);
		}
		const FVector Scatter(FMath::FRandRange(-25.0, 25.0), FMath::FRandRange(-20.0, 20.0), 42.0);
		Numbers.Add({ .At = Hit.Target->GetCenter() + Scatter, .Speed = FVector2D(FMath::FRandRange(-34.0, 34.0), -150.0), .Text = FString::FromInt(Hit.Damage), .Kind = Hit.Kind });
	});
	Hero.OnHurt.AddSPLambda(this, [this](const FMindHurt& Hurt) { Wounds.Add({ Hurt.From }); });
}

void FMindOverlay::Advance(double Delta)
{
	for (FNumber& Number : Numbers)
	{
		Number.Age += Delta;
		Number.Speed *= FMath::Exp(-4.2 * Delta);
		Number.Drift += Number.Speed * Delta;
	}
	Numbers.RemoveAll([](const FNumber& Number) { return Number.Age > NumberTime; });
	for (FWound& Wound : Wounds)
	{
		Wound.Age += Delta;
	}
	Wounds.RemoveAll([](const FWound& Wound) { return Wound.Age > 1.0; });

	FVector Eye, Way;
	Hero.GetAim(Eye, Way);
	const UMindTarget* Aimed = Hero.Combat().AimRay(MindData::Rules().Hud.NameAim, AimSlack).Target;
	const bool bCine = UMindStage::Get(*Hero.GetWorld()).Cine >= 0.5;
	const AMindEnemy* Boss = UMindHorde::Get(*Hero.GetWorld()).GetBoss();
	for (UMindTarget* Target : Hero.GetWorld()->GetSubsystem<UMindTargets>()->All)
	{
		FPlate& Plate = Plates.FindOrAdd(Target);
		if (Target->GetOwner()->IsHidden())
		{
			Plate = {};
			continue;
		}
		if (const AMindEnemy* Enemy = Cast<AMindEnemy>(Target->GetOwner()))
		{
			// na multidão só se apresentam os grandes, quem acabou de chegar e quem está sob a mira
			Plate.Seen += Delta;
			const bool bNamed = Target->bAlive && Enemy != Boss && !bCine && (Enemy->GetData().IsBig() || Target == Aimed || Plate.Seen < Introduction) && FVector::Dist(Eye, Enemy->GetFeet()) < MindData::Rules().Overlay.NameRange;
			Plate.Name = MindMath::MoveToward(Plate.Name, bNamed ? 1.0 : 0.0, Delta * 4.0);
		}
		Plate.Hold = FMath::Max(0.0, Plate.Hold - Delta);
		Plate.Hit = FMath::Max(0.0, Plate.Hit - Delta * 5.0);
		Plate.Bar = MindMath::MoveToward(Plate.Bar, Plate.Hold > 0.0 && Target->bAlive ? 1.0 : 0.0, Delta * 5.0);
		const double Life = static_cast<double>(Target->Hp) / Target->MaxHp;
		Plate.Chip = FMath::Max(Life, MindMath::Approach(Plate.Chip, Life, 5.0, Delta));
	}
}

// --- desenho ------------------------------------------------------------------------------------

void FMindOverlay::Draw(FMindPainter& Painter, const FMindLens& Lens) const
{
	DrawThreats(Painter, Lens);
	const AMindEnemy* Boss = UMindHorde::Get(*Hero.GetWorld()).GetBoss();
	for (const TPair<TWeakObjectPtr<UMindTarget>, FPlate>& Pair : Plates)
	{
		const UMindTarget* Target = Pair.Key.Get();
		if (!Target || (Boss && Target->GetOwner() == Boss))
		{
			continue;
		}
		if (Pair.Value.Name > 0.0)
		{
			DrawName(Painter, Lens, *CastChecked<AMindEnemy>(Target->GetOwner()), Pair.Value);
		}
		if (Pair.Value.Bar > 0.0)
		{
			DrawBar(Painter, Lens, *Target, Pair.Value);
		}
	}
	DrawNumbers(Painter, Lens);
}

void FMindOverlay::DrawBar(FMindPainter& Painter, const FMindLens& Lens, const UMindTarget& Target, const FPlate& Plate) const
{
	FVector2D At;
	if (!Lens.Project(Target.GetTop(), At) || !FBox2D(FVector2D(-260.0), FVector2D(Painter.GetWide() + 260.0, Painter.GetTall() + 260.0)).IsInside(At))
	{
		return;
	}
	const AMindEnemy* Enemy = Cast<AMindEnemy>(Target.GetOwner());
	const double Whole = Enemy ? (Enemy->GetData().IsBig() ? 150.0 : 92.0) : (Target.MaxHp > ToughDummy ? 158.0 : 124.0);
	const double Scale = FMath::Clamp(900.0 / FVector::Dist(Lens.GetEye(), Target.GetTop()), 0.55, 1.15);
	const FVector2D Size = FVector2D(Whole, 9.0) * Scale;
	const FVector2D Corner = At - FVector2D(Size.X * 0.5, Size.Y);
	const double Life = static_cast<double>(Target.Hp) / Target.MaxHp;
	Painter.Fill(Corner - 1.0, Size + 2.0, MindEffects::Color(0.03, 0.015, 0.02, 0.82 * Plate.Bar));
	Painter.Fill(Corner, { Size.X * Plate.Chip, Size.Y }, MindEffects::Color(1.0, 0.80, 0.55, 0.85 * Plate.Bar));
	Painter.Fill(Corner, { Size.X * Life, Size.Y }, Clear(Mix(Kit().CrimsonHot, FLinearColor::White, Plate.Hit * 0.7), Plate.Bar), Clear(Mix(Kit().Crimson, FLinearColor::White, Plate.Hit * 0.7), Plate.Bar));
	// a moldura tem 30 de altura e o vão interno 14: o ferro abraça a barra
	const double Iron = Size.Y / 12.0;
	const FVector2D Grow = FVector2D(24.0, 9.0) * Iron;
	Painter.Frame(TEXT("bar"), Corner - Grow, Size + Grow * 2.0, 34.0, Iron, White(Plate.Bar));
}

/** Nome e classe sobre a cabeça, na cor da ameaça: branco, amarelo, laranja e vermelho. */
void FMindOverlay::DrawName(FMindPainter& Painter, const FMindLens& Lens, const AMindEnemy& Enemy, const FPlate& Plate) const
{
	const FVector Top = Enemy.GetTarget().GetTop() + FVector(0.0, 0.0, 12.0);
	FVector2D At;
	if (!Lens.Project(Top, At))
	{
		return;
	}
	const double Distance = FVector::Dist(Lens.GetEye(), Top);
	const double Range = MindData::Rules().Overlay.NameRange;
	const double Alpha = Plate.Name * (1.0 - MindMath::SmoothStep(Range - 400.0, Range, Distance));
	const FLinearColor Color = Enemy.IsAngry() ? MindEffects::Hex(TEXT("ff5a48")) : MindData::Rules().Enemy.Threat[Enemy.GetData().Threat];
	Painter.Write(Enemy.GetData().GetTitle(), At - FVector2D(0.0, Plate.Bar > 0.0 ? 16.0 : 4.0), { .Font = EMindFont::Bold, .Size = FMath::FloorToDouble(FMath::Clamp(23000.0 / Distance, 15.0, 25.0)), .Color = Clear(Color, Alpha), .Outline = 2.0, .OutlineColor = MindEffects::Color(0.02, 0.01, 0.015, 0.75), .Anchor = 0.5 });
}

/** Quem prepara um golpe fora da vista ganha uma adaga na borda da tela; golpes recebidos marcam a direção em volta da mira. */
void FMindOverlay::DrawThreats(FMindPainter& Painter, const FMindLens& Lens) const
{
	const FVector2D Middle(Painter.GetWide() * 0.5, Painter.GetTall() * 0.5);
	const FVector Ahead = FRotator(0.0, Hero.View.Yaw, 0.0).Vector();
	const FVector Right(-Ahead.Y, Ahead.X, 0.0);
	const auto ToScreen = [&](const FVector& Point)
	{
		const FVector Way = Point - Hero.GetFeet();
		return FVector2D(Way | Right, -(Way | Ahead)).GetSafeNormal();
	};
	for (const AMindEnemy* Enemy : UMindHorde::Get(*Hero.GetWorld()).Living)
	{
		const FMindEnemyAttack* Attack = Enemy->GetAttack();
		FVector2D At;
		if (!Attack || (Lens.Project(Enemy->GetTarget().GetCenter(), At) && FBox2D(FVector2D(30.0), FVector2D(Painter.GetWide() - 30.0, Painter.GetTall() - 30.0)).IsInside(At)))
		{
			continue;
		}
		const FVector2D Way = ToScreen(Enemy->GetFeet());
		const FVector2D Side(Way.Y, -Way.X);
		const double Share = Enemy->GetWindupShare();
		const FLinearColor Color = MindEffects::Hex(Attack->Kind == EMindHitKind::Heavy || Attack->Area > 0.0f ? TEXT("ff3a2a") : TEXT("ffc25a"));
		At = Middle + Way * FVector2D(Painter.GetWide() * 0.40, Painter.GetTall() * 0.38);
		Painter.Shape({ At + Way * (26.0 + 8.0 * Share), At + Side * 12.0, At - Way * 10.0, At - Side * 12.0 }, MindEffects::Color(0.03, 0.01, 0.015, 0.7));
		Painter.Shape({ At + Way * (20.0 + 8.0 * Share), At + Side * 8.0, At - Way * 6.0, At - Side * 8.0 }, Clear(Color, 0.45 + 0.55 * Share));
	}
	for (const FWound& Wound : Wounds)
	{
		const FVector2D Way = ToScreen(Wound.From);
		if (Way.IsNearlyZero())
		{
			continue;
		}
		const double Turn = FMath::Atan2(Way.Y, Way.X);
		TArray<FVector2D, TInlineAllocator<13>> Arc;
		for (int32 I = 0; I < 13; ++I)
		{
			const double Angle = Turn + FMath::Lerp(-0.36, 0.36, I / 12.0);
			Arc.Add(Middle + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * 150.0);
		}
		const FLinearColor Color = MindEffects::Color(1.0, 0.16, 0.12, 0.8 * (1.0 - Wound.Age));
		Painter.Line(Arc, [&](double) { return Color; }, 7.0 * (1.0 - Wound.Age * 0.6));
	}
}

void FMindOverlay::DrawNumbers(FMindPainter& Painter, const FMindLens& Lens) const
{
	for (const FNumber& Number : Numbers)
	{
		FVector2D At;
		if (!Lens.Project(Number.At, At))
		{
			continue;
		}
		const FMindNumberStyle& Style = MindData::Rules().Overlay.Style[Number.Kind];
		const double Alpha = 1.0 - MindMath::SmoothStep(0.55, 1.0, Number.Age / NumberTime);
		const FMindPainter::FAt Here(Painter, At + Number.Drift, 1.0 + 0.75 * FMath::Square(FMath::Max(0.0, 1.0 - Number.Age / 0.13)));
		Painter.Write(Number.Text, FVector2D::ZeroVector, { .Font = EMindFont::Number, .Size = static_cast<double>(Style.Size), .Color = Clear(Mix(Style.Color, FLinearColor::White, FMath::Clamp(1.0 - Number.Age / 0.10, 0.0, 1.0)), Alpha), .Outline = 2.0, .OutlineColor = MindEffects::Color(0.03, 0.01, 0.02, 0.75), .Anchor = 0.5 });
	}
}
