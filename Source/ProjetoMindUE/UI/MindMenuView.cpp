#include "UI/MindMenuView.h"

#include "Combat/MindCombat.h"
#include "Core/MindMatch.h"
#include "Core/MindMath.h"
#include "Core/MindRecords.h"
#include "Core/MindScore.h"
#include "Data/MindCatalog.h"
#include "Data/MindWeaponData.h"
#include "Fx/MindEffects.h"
#include "Horde/MindHorde.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Player/MindHero.h"
#include "UI/MindDeck.h"
#include "UI/MindInk.h"
#include "UI/MindKeys.h"
#include "UI/MindPainter.h"

using namespace MindInk;

namespace
{
	/** Tamanho de um portão na tela, e a escala da arte do arco, feita para 660 de largura. */
	const FVector2D GateSize(372.0, 560.0);
	constexpr double GateScale = 372.0 / 660.0;
	constexpr double GateFoot = 34.0;
	constexpr int32 StoneCount = 10;

	UMaterialInstanceDynamic* Make(const TCHAR* Id)
	{
		return UMaterialInstanceDynamic::Create(MindData::Catalog(TEXT("Fx")).Find<UMaterialInterface>(Id), nullptr);
	}

	double GetFadeTime(EMindMenu Kind)
	{
		switch (Kind)
		{
		case EMindMenu::Main:
			return 0.9;
		case EMindMenu::Result:
			return 0.5;
		case EMindMenu::Gates:
		case EMindMenu::Arsenal:
			return 0.22;
		default:
			return 0.16;
		}
	}

	/** Abre por cima de outra: ao voltar dela, a de baixo já estava lá. */
	bool IsSheet(EMindMenu Kind) { return Kind == EMindMenu::Gates || Kind == EMindMenu::Options || Kind == EMindMenu::Credits; }
}

FMindMenuView::FMindMenuView(AMindHero& InHero, FMindMenu& InMenu)
	: Hero(InHero)
	, Menu(InMenu)
	, Backdrop(Make(TEXT("backdrop")))
	, Medal(Make(TEXT("rosace")))
	, Arcade(Make(TEXT("arcade")))
{
	const FLinearColor Shape(FVector4(540.0 * GateScale, GateSize.Y - 100.0 * GateScale - GateFoot, 414.8 * GateScale, 0.84));
	for (const FMindDifficulty& Rank : MindData::Rules().Horde.Ranks)
	{
		UMaterialInstanceDynamic* Material = Make(TEXT("gate_ui"));
		Material->SetVectorParameterValue(TEXT("Arch"), Shape);
		Material->SetVectorParameterValue(TEXT("Tint"), Rank.Color);
		Panes.Emplace(Material);
	}
	Stones.SetNumZeroed(MindData::Rules().GateMenu.Stats.Num());
}

TArray<FMindTally> FMindMenuView::ReadResult(const AMindHero& Hero)
{
	const UMindScore& Score = UMindScore::Get(*Hero.GetWorld());
	const UMindHorde& Horde = UMindHorde::Get(*Hero.GetWorld());
	const FMindStyleRules& Style = MindData::Rules().Style;
	return {
		{ TEXT("Hordas vencidas"), FString::Printf(TEXT("%d de %d"), Horde.GetCleared(), Horde.GetRank().Waves) },
		{ TEXT("Tempo"), Clock(Score.Time) },
		{ TEXT("Inimigos abatidos"), FString::FromInt(Score.Kills) },
		{ TEXT("Dano causado"), FString::FromInt(Score.Damage) },
		{ TEXT("Maior combo"), FString::FromInt(Hero.Combat().GetBestCombo()) },
		{ TEXT("Melhor estilo"), Score.BestRank > 0 ? Style.Ranks[Score.BestRank] : FString(TEXT("—")), Score.BestRank },
		{ TEXT("Esquivas no último instante"), FString::FromInt(Score.Evades) },
		{ TEXT("Dano sofrido"), FString::FromInt(Score.Hurt) } };
}

FString FMindMenuView::ReadRecord(int32 Level)
{
	const TOptional<FMindRecord> Record = MindRecords::Get(Level);
	if (!Record)
	{
		return TEXT("Ainda não desafiado");
	}
	return (Record->bWon ? TEXT("Selado em ") + Clock(Record->Seconds) : FString::Printf(TEXT("Melhor: %d de %d hordas"), Record->Waves, MindData::Rules().Horde.Ranks[Level].Waves)) + FString::Printf(TEXT("  ·  maior combo %d"), Record->Combo);
}

void FMindMenuView::Follow()
{
	const EMindMenu Kind = Menu.GetKind();
	const bool bNew = Shown != Kind;
	if (bNew)
	{
		const bool bReturned = IsSheet(Shown) && !IsSheet(Kind);
		FadeTime = bReturned ? 0.16 : GetFadeTime(Kind);
		MainAge = Kind == EMindMenu::Main && !bReturned ? 0.0 : MainAge;
		Shown = Kind;
		Age = 0.0;
		Note = {};
	}
	if (bNew || Tab != Menu.GetTab() || Glow.Num() != Menu.GetItems().Num())
	{
		Tab = Menu.GetTab();
		Glow.Init(0.0, Menu.GetItems().Num());
		Scrolled = 0.0;
	}
}

void FMindMenuView::Advance(double Delta)
{
	Follow();
	Age += Delta;
	MainAge += Delta;
	for (int32 I = 0; I < Glow.Num(); ++I)
	{
		// enquanto se escolhe a arma, o portão marcado continua aceso
		const bool bGate = Shown == EMindMenu::Gates && I < FMindMenu::GateCount;
		const double Want = I == Menu.GetMarkedIndex() || (bGate && I == Menu.GetGate()) ? 1.0 : 0.0;
		const EMindChoice Choice = Menu.GetItems()[I].Choice;
		const bool bLinear = Choice == EMindChoice::Row || Choice == EMindChoice::Become || Choice == EMindChoice::Equip || Choice == EMindChoice::Holster;
		Glow[I] = bLinear ? MindMath::MoveToward(Glow[I], Want, Delta * 8.0) : MindMath::Approach(Glow[I], Want, bGate ? 9.0 : 16.0, Delta);
	}
	AdvanceScroll(Delta);
	if (Shown == EMindMenu::Main)
	{
		// a rosácea se acende devagar quando o jogo abre
		const double Lit = 0.5 - 0.5 * FMath::Cos(UE_DOUBLE_PI * FMath::Clamp((MainAge - 0.3) / 2.4, 0.0, 1.0));
		Medal->SetScalarParameterValue(TEXT("Inner"), 0.32);
		Medal->SetVectorParameterValue(TEXT("Look"), FLinearColor(1.0f, Lit, 1.0f, 0.0f));
		Medal->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
	}
	if (Shown == EMindMenu::Arsenal)
	{
		if (const TOptional<FMindArsenalNote> Next = MindArsenal::Describe(Hero, Menu.GetMarked()); Next || Note.Bars.IsEmpty())
		{
			Note = Next.Get(FMindArsenalNote{ FString(), FString(), MindArsenal::GetBars(Hero.GetWeapon()), &Hero.GetWeapon() });
		}
		for (int32 I = 0; I < Note.Bars.Num(); ++I)
		{
			Bars[I] = MindMath::Approach(Bars[I], Note.Bars[I], 12.0, Delta);
		}
	}
	if (Shown == EMindMenu::Gates)
	{
		const FMindDifficulty& Rank = MindData::Rules().Horde.Ranks[Menu.GetGate()];
		const double Values[] = { static_cast<double>(Rank.Waves), Rank.Count, Rank.Damage, Rank.Hp };
		for (int32 I = 0; I < Stones.Num(); ++I)
		{
			const FMindStatBar& Stat = MindData::Rules().GateMenu.Stats[I];
			Stones[I] = MindMath::Approach(Stones[I], FMath::Clamp((Values[I] - Stat.Min) / (Stat.Max - Stat.Min), 0.06, 1.0), 10.0, Delta);
			Panes[I]->SetScalarParameterValue(TEXT("Focus"), Glow[I]);
		}
	}
	if (Shown == EMindMenu::Result)
	{
		const double After = Age - 1.8;
		Medal->SetScalarParameterValue(TEXT("Inner"), 0.48);
		Medal->SetVectorParameterValue(TEXT("Look"), FLinearColor(MindMath::SmoothStep(0.3, 1.8, Age), 1.0 + (After > 0.0 ? 0.6 * FMath::Exp(-3.0 * After) : 0.0), 0.0f, 0.75f));
		Medal->SetVectorParameterValue(TEXT("Tint"), MindData::Rules().Style.RankColors[UMindMatch::Get(*Hero.GetWorld()).GetGrade()]);
	}
}

// --- desenho ------------------------------------------------------------------------------------

void FMindMenuView::Draw(FMindPainter& Painter)
{
	Follow();
	const double Before = Painter.Alpha;
	Painter.Alpha *= Presence * (1.0 - FMath::Square(1.0 - FMath::Min(Age / FadeTime, 1.0)));
	// nestas duas a praça aparece ao lado
	if (Shown != EMindMenu::None && Shown != EMindMenu::Main && Shown != EMindMenu::Arsenal)
	{
		DrawBackdrop(Painter, Shown == EMindMenu::Pause || Shown == EMindMenu::Result ? 0.9 : 1.0);
	}
	if (Shown == EMindMenu::Main)
	{
		// o arco vai de alto a baixo em qualquer janela
		DrawMain(Painter);
	}
	const FMindPainter::FAt Page(Painter, { 0.0, Painter.GetPageTop() });
	switch (Shown)
	{
	case EMindMenu::Options:
		DrawOptions(Painter);
		break;
	case EMindMenu::Credits:
		DrawCredits(Painter);
		break;
	case EMindMenu::Arsenal:
		DrawArsenal(Painter);
		break;
	case EMindMenu::Pause:
		DrawPause(Painter);
		break;
	case EMindMenu::Gates:
		DrawGates(Painter);
		break;
	case EMindMenu::Result:
		DrawResult(Painter);
		break;
	default:
		break;
	}
	Painter.Alpha = Before;
}

void FMindMenuView::DrawBackdrop(FMindPainter& Painter, double Strength) const
{
	Painter.Blur(14.0 * Strength * Painter.Alpha);
	Backdrop->SetVectorParameterValue(TEXT("Page"), FLinearColor(Painter.GetWide(), Painter.GetTall(), Strength, 0.0f));
	Painter.Pane(*Backdrop, FVector2D::ZeroVector, { Painter.GetWide(), Painter.GetTall() });
}

/** A adaga aponta para a opção marcada, e uma faixa de sangue cresce por trás do texto. */
void FMindMenuView::DrawItem(FMindPainter& Painter, int32 Index, const FVector2D& At, double Wide, bool bLarge) const
{
	FMindMenuItem& Item = Menu.GetItems()[Index];
	const double Tall = bLarge ? 66.0 : 52.0;
	const double Lit = Glow[Index];
	Item.Area = FBox2D(Painter.Locate(At), Painter.Locate(At + FVector2D(Wide, Tall)));
	const FMindPainter::FAt Here(Painter, At);
	const double Middle = Tall * 0.5;
	if (Lit < 0.99)
	{
		Painter.Lozenge({ 16.0, Middle }, 4.0, 6.0, Clear(Kit().Gold, 0.65 * (1.0 - Lit)));
	}
	if (Lit > 0.01)
	{
		const double Top = Tall * 0.12;
		const double Low = Tall * 0.88;
		const double End = Wide * (0.25 + 0.75 * Lit);
		const FLinearColor Blood = Clear(Kit().Crimson, 0.55 * Lit);
		Painter.Shape({ { 8.0, Top }, { End, Top }, { End, Low }, { 8.0, Low }, { -6.0, Middle } }, [&](const FVector2D& Point) { return Clear(Blood, Blood.A * FMath::Clamp((End - Point.X) / (End - 8.0), 0.0, 1.0)); });
		for (const double Edge : { Top, Low })
		{
			Painter.Fade({ 8.0, Edge }, { End, Edge }, Clear(Kit().Gold, 0.75 * Lit), Clear(Kit().Gold, 0.0), 1.4);
		}
		const FVector2D Dagger = FVector2D(92.0, 40.0) * (bLarge ? 1.0 : 0.76);
		Painter.Picture(TEXT("dagger"), { -16.0 * (1.0 - Lit), Middle - Dagger.Y * 0.5 }, Dagger, White(Lit));
	}
	const double Size = bLarge ? 41.0 : 31.0;
	Painter.Write(Item.Label, { 40.0 + (bLarge ? 54.0 : 40.0) * Lit, Middle + Size * 0.31 }, { .Font = EMindFont::Strong, .Size = Size, .Color = Mix(Kit().Text, MindEffects::Hex(TEXT("fff6e4")), Lit) });
}

void FMindMenuView::DrawPause(FMindPainter& Painter) const
{
	const UMindScore& Score = UMindScore::Get(*Hero.GetWorld());
	constexpr double Left = 130.0;
	const int32 Count = Menu.GetItems().Num();
	double Y = 540.0 - (270.0 + 70.0 * Count) * 0.5;
	Painter.Write(TEXT("Pausa"), { Left, Y + 84.0 }, { .Font = EMindFont::Logo, .Size = 104.0, .Color = Kit().Ivory });
	Painter.Ornament({ Left + 75.0, Y + 134.0 }, 620.0);
	Y += 170.0;
	for (int32 I = 0; I < Count; ++I)
	{
		DrawItem(Painter, I, { Left, Y });
		Y += 70.0;
	}
	Y += 26.0;
	const FMindStyleRules& Style = MindData::Rules().Style;
	double X = Left;
	const TTuple<const TCHAR*, FString, EMindFont> Tallies[] = { { TEXT("Tempo"), Clock(Score.Time), EMindFont::Number }, { TEXT("Dano"), FString::FromInt(Score.Damage), EMindFont::Number }, { TEXT("Maior combo"), FString::FromInt(Hero.Combat().GetBestCombo()), EMindFont::Number },
		{ TEXT("Estilo"), Score.BestRank > 0 ? Style.Ranks[Score.BestRank] : FString(TEXT("—")), EMindFont::Black }, { TEXT("Abates"), FString::FromInt(Score.Kills), EMindFont::Number } };
	for (const auto& [Name, Value, Font] : Tallies)
	{
		Painter.Write(Name, { X, Y + 22.0 }, { .Font = EMindFont::Title, .Size = 24.0, .Color = Kit().Gold });
		Painter.Write(Value, { X, Y + 60.0 }, { .Font = Font, .Size = 35.0, .Color = Kit().Ivory });
		X += FMath::Max(Painter.Measure(Name, EMindFont::Title, 24.0), Painter.Measure(Value, Font, 35.0)) + 38.0;
	}

	const TArray<FMindControl> Controls = FMindDeck::GetControls(Hero, bPad);
	constexpr double Step = 39.0;
	const FVector2D Size(668.0, 176.0 + Step * Controls.Num());
	const FVector2D At(Painter.GetWide() - Left - Size.X, 540.0 - Size.Y * 0.5);
	Painter.Panel(At, Size, 0.80);
	Painter.Write(TEXT("Controles"), { At.X + Size.X * 0.5, At.Y + 92.0 }, { .Font = EMindFont::Strong, .Size = 40.0, .Color = Kit().Ivory, .Anchor = 0.5 });
	double Row = At.Y + 142.0;
	for (const FMindControl& Control : Controls)
	{
		Painter.Write(Control.Text, { At.X + 54.0, Row }, { .Font = EMindFont::Body, .Size = 26.0, .Color = Kit().Text });
		double End = At.X + Size.X - 54.0;
		for (int32 I = Control.Keys.Num() - 1; I >= 0; --I)
		{
			const double Wide = Painter.GetKeyWidth(Control.Keys[I], 21.0, 34.0);
			End -= Wide;
			Painter.Key(Control.Keys[I], { End, Row - 25.0 }, { Wide, 33.0 }, 21.0);
			End -= 8.0;
		}
		Row += Step;
	}
}

// --- escolha do portão --------------------------------------------------------------------------

void FMindMenuView::DrawGates(FMindPainter& Painter) const
{
	const double Middle = Painter.GetWide() * 0.5;
	Painter.Write(TEXT("Escolha o portão"), { Middle, 80.0 }, { .Font = EMindFont::Logo, .Size = 80.0, .Color = Kit().Ivory, .Anchor = 0.5 });
	Painter.Ornament({ Middle, 122.0 }, Painter.GetWide() * 0.5 - 200.0, true);
	constexpr double Gap = 26.0;
	const double Left = Middle - (GateSize.X * 4.0 + Gap * 3.0) * 0.5;
	for (int32 I = 0; I < FMindMenu::GateCount; ++I)
	{
		DrawGate(Painter, I, { Left + (GateSize.X + Gap) * I, 142.0 });
	}

	const FMindDifficulty& Rank = MindData::Rules().Horde.Ranks[Menu.GetGate()];
	const double TextLeft = Middle - 720.0;
	Painter.Write(Rank.Name.ToString(), { TextLeft, 762.0 }, { .Font = EMindFont::Strong, .Size = 44.0, .Color = Mix(Rank.Color, FLinearColor::White, 0.45) });
	double Y = 804.0;
	for (const FString& Line : Painter.Wrap(Rank.Text.ToString(), EMindFont::Body, 27.0, 800.0))
	{
		Painter.Write(Line, { TextLeft, Y }, { .Font = EMindFont::Body, .Size = 27.0, .Color = Kit().Text });
		Y += 34.0;
	}
	Painter.Write(ReadRecord(Menu.GetGate()), { TextLeft, Y + 8.0 }, { .Font = EMindFont::Bold, .Size = 25.0, .Color = Kit().Gold });

	const double BarLeft = Middle + 120.0;
	const FLinearColor Lit = Mix(Rank.Color, FLinearColor::White, 0.15);
	for (int32 I = 0; I < Stones.Num(); ++I)
	{
		const double Row = 750.0 + I * 36.0;
		Painter.Write(MindData::Rules().GateMenu.Stats[I].Label.ToString(), { BarLeft, Row + 8.0 }, { .Font = EMindFont::Body, .Size = 27.0, .Color = Kit().Text });
		for (int32 J = 0; J < StoneCount; ++J)
		{
			// dez pedras: acendem conforme o valor
			const FVector2D At(BarLeft + 180.0 + J * 42.0, Row);
			const double Share = FMath::Clamp(Stones[I] * StoneCount - J, 0.0, 1.0);
			Painter.Lozenge(At, 12.0, 14.0, MindEffects::Color(0.05, 0.03, 0.04, 0.9));
			if (Share > 0.02)
			{
				Painter.Lozenge(At, 9.5 * Share, 11.5 * Share, Lit);
			}
			Painter.Line({ At + FVector2D(0.0, -14.0), At + FVector2D(12.0, 0.0), At + FVector2D(0.0, 14.0), At + FVector2D(-12.0, 0.0), At + FVector2D(0.0, -14.0) }, [](double) { return Clear(Kit().Gold, 0.45); }, 1.2);
		}
	}

	const FMindHeroClassRules& Class = MindData::Rules().Player.Classes[Hero.GetHeroClass()];
	const UMindWeaponData& Weapon = Hero.GetWeapon();
	DrawTurn(Painter, FMindMenu::ClassRow, { Middle - 290.0, 926.0 }, Hero.IsMage() ? TEXT("icon_classe_mago") : TEXT("icon_classe_guerreiro"), Class.Name.ToString());
	DrawTurn(Painter, FMindMenu::WeaponRow, { Middle - 290.0, 988.0 }, Weapon.Id, Weapon.DisplayName.ToString());
	DrawItem(Painter, FMindMenu::BackRow, { Middle - 720.0, 990.0 }, 260.0, false);
	const FMindText Hint = { .Font = EMindFont::Body, .Size = 24.0, .Color = Clear(Kit().Muted, 0.95), .Anchor = 1.0 };
	Painter.Write(FString::Printf(TEXT("Arsenal durante a luta: %s"), *MindKeys::GetLabel(TEXT("Inventory"), bPad)), { Middle + 720.0, 962.0 }, Hint);
	Painter.Write(bPad ? TEXT("A luta    B volta") : TEXT("Enter luta    Esc volta"), { Middle + 720.0, 1024.0 }, Hint);
}

/** Um portão: arco de ferro, vórtice na cor da classificação e a letra acesa no meio. */
void FMindMenuView::DrawGate(FMindPainter& Painter, int32 Level, const FVector2D& At) const
{
	const FMindDifficulty& Rank = MindData::Rules().Horde.Ranks[Level];
	const double Lit = Glow[Level];
	const double Tall = GateSize.Y - GateFoot;
	const double Middle = GateSize.X * 0.5;
	Menu.GetItems()[Level].Area = FBox2D(Painter.Locate(At), Painter.Locate(At + GateSize));
	const FMindPainter::FAt Here(Painter, At);
	Painter.Pane(*Panes[Level], FVector2D(60.0, 100.0) * GateScale, { 540.0 * GateScale, Tall - 100.0 * GateScale });
	const FLinearColor Iron = Mix(MindEffects::Color(0.62, 0.60, 0.63), FLinearColor::White, Lit);
	Painter.Picture(TEXT("arch"), FVector2D::ZeroVector, { GateSize.X, Tall }, Iron, FVector2D::ZeroVector, { 1.0, Tall / (1140.0 * GateScale) });
	Painter.Picture(TEXT("rule"), { Middle - 120.0, Tall - 40.0 }, { 240.0, 80.0 }, Iron);
	{
		const FMindPainter::FAt Letter(Painter, { Middle, GateSize.Y * 0.60 }, 1.0 + 0.06 * Lit);
		constexpr double Size = 172.0;
		const FVector2D Base(0.0, Size * 0.33);
		const FString Name = Rank.Rank.ToString();
		const double Pulse = 0.85 + 0.15 * FMath::Sin(FApp::GetCurrentTime() * 3.0 + Level);
		for (const auto& [Edge, Alpha] : { TPair<double, double>(8.0, 0.10), TPair<double, double>(4.0, 0.20) })
		{
			Painter.Write(Name, Base, { .Font = EMindFont::Black, .Size = Size, .Color = Clear(Rank.Color, Alpha * Lit * Pulse), .Outline = Edge, .OutlineColor = Clear(Rank.Color, 1.0), .Anchor = 0.5 });
		}
		Painter.Write(Name, Base, { .Font = EMindFont::Black, .Size = Size, .Color = Mix(Kit().Muted, Mix(Rank.Color, FLinearColor::White, 0.55), 0.25 + 0.75 * Lit), .Outline = 3.0, .OutlineColor = MindEffects::Color(0.02, 0.008, 0.014, 0.75), .Anchor = 0.5 });
	}
	Painter.Write(Rank.Name.ToString(), { Middle, GateSize.Y * 0.86 }, { .Font = EMindFont::Strong, .Size = 36.0, .Color = Mix(Kit().Text, FLinearColor::White, Lit), .Outline = 2.0, .OutlineColor = Black(0.6), .Anchor = 0.5 });
}

/** A classe ou a arma que vai lutar, com setas para trocar. */
void FMindMenuView::DrawTurn(FMindPainter& Painter, int32 Index, const FVector2D& At, FName Icon, const FString& Name) const
{
	const FVector2D Size(580.0, 56.0);
	const double Lit = Glow[Index];
	Menu.GetItems()[Index].Area = FBox2D(Painter.Locate(At), Painter.Locate(At + Size));
	const FMindPainter::FAt Here(Painter, At);
	const double Middle = Size.X * 0.5;
	if (Lit > 0.01)
	{
		for (const double Side : { -1.0, 1.0 })
		{
			const FLinearColor Blood = Clear(Kit().Crimson, 0.50 * Lit);
			const double End = Middle + Side * Middle;
			Painter.Shape({ { Middle, 4.0 }, { End, 4.0 }, { End, 52.0 }, { Middle, 52.0 } }, [&](const FVector2D& Point) { return Clear(Blood, Blood.A * FMath::Abs(End - Point.X) / Middle); });
		}
	}
	const FVector2D Picture = Painter.GetSize(Icon);
	const double Wide = 40.0 * Picture.X / Picture.Y;
	const double Text = Painter.Measure(Name, EMindFont::Strong, 31.0);
	const double Left = Middle - (Wide + 18.0 + Text) * 0.5;
	Painter.Picture(Icon, { Left, 8.0 }, { Wide, 40.0 }, Index == FMindMenu::ClassRow ? Kit().Ivory : White(0.94));
	Painter.Write(Name, { Left + Wide + 18.0, 38.0 }, { .Font = EMindFont::Strong, .Size = 31.0, .Color = Mix(Kit().Text, MindEffects::Hex(TEXT("fff6e4")), Lit) });
	const FLinearColor Arrow = Mix(Clear(Kit().Gold, 0.7), Clear(Kit().CrimsonHot, 1.0), Lit);
	for (const double Side : { -1.0, 1.0 })
	{
		const FVector2D Tip(Middle + Side * (Middle - 14.0), 28.0);
		Painter.Line({ Tip + FVector2D(-10.0 * Side, -12.0), Tip, Tip + FVector2D(-10.0 * Side, 12.0) }, [&](double) { return Arrow; }, 3.0);
	}
}

// --- resultado ----------------------------------------------------------------------------------

void FMindMenuView::DrawResult(FMindPainter& Painter) const
{
	const UMindMatch& Match = UMindMatch::Get(*Hero.GetWorld());
	const FMindDifficulty& Rank = UMindHorde::Get(*Hero.GetWorld()).GetRank();
	const FMindStyleRules& Style = MindData::Rules().Style;
	const int32 Grade = Match.GetGrade();
	const double Middle = Painter.GetWide() * 0.5;
	const FLinearColor Tone = Match.HasWon() ? Mix(Rank.Color, FLinearColor::White, 0.4) : Kit().CrimsonHot;
	Painter.Write(Match.HasWon() ? TEXT("Portões selados") : TEXT("Você caiu"), { Middle, 158.0 }, { .Font = EMindFont::Logo, .Size = 118.0, .Color = Mix(Kit().Ivory, Tone, 0.25), .Anchor = 0.5 });
	Painter.Write(FString::Printf(TEXT("%s  ·  Portão %s  ·  %s"), *Rank.Name.ToString(), *Rank.Rank.ToString(), *MindData::Rules().Player.Classes[Hero.GetHeroClass()].Name.ToString()), { Middle, 212.0 }, { .Font = EMindFont::Title, .Size = 32.0, .Color = Kit().Gold, .Anchor = 0.5 });
	Painter.Ornament({ Middle, 256.0 }, Painter.GetWide() * 0.5 - 200.0, true);

	const TArray<FMindTally> Tallies = ReadResult(Hero);
	constexpr double Step = 41.0;
	const FVector2D Size(640.0, 116.0 + Step * Tallies.Num());
	constexpr double Round = 330.0;
	const FVector2D At(Middle - (Round + 90.0 + Size.X) * 0.5 + Round + 90.0, 320.0);
	const FVector2D Heart(At.X - 90.0 - Round * 0.5, At.Y + Size.Y * 0.5);
	constexpr double Glazed = Round * 97.0 / 130.0;
	Painter.Pane(*Medal, Heart - Glazed * 0.5, FVector2D(Glazed));
	Painter.Picture(TEXT("medal"), Heart - Round * 0.5, FVector2D(Round));
	const double Letter = Grade >= 7 ? 80.0 : Grade == 6 ? 104.0 : 128.0;
	Painter.Write(Style.Ranks[Grade], Heart + FVector2D(0.0, Letter * 0.33), { .Font = EMindFont::Black, .Size = Letter, .Color = Mix(Style.RankColors[Grade], FLinearColor::White, 0.25), .Outline = 4.0, .OutlineColor = Black(0.65), .Anchor = 0.5 });

	Painter.Panel(At, Size, 0.80);
	double Row = At.Y + 58.0 + 30.0;
	for (const FMindTally& Tally : Tallies)
	{
		Painter.Write(Tally.Name, { At.X + 58.0, Row }, { .Font = EMindFont::Body, .Size = 28.0, .Color = Kit().Text });
		// na fonte dos números o S parece um 5
		const FMindText Plain = { .Font = EMindFont::Number, .Size = 30.0, .Color = Kit().Ivory, .Anchor = 1.0 };
		const FMindText Gothic = { .Font = EMindFont::Black, .Size = 32.0, .Color = Style.RankColors[Tally.Rank], .Anchor = 1.0 };
		Painter.Write(Tally.Value, { At.X + Size.X - 58.0, Row }, Tally.Rank > 0 ? Gothic : Plain);
		Row += Step;
	}
	double Y = At.Y + Size.Y + 30.0;
	for (int32 I = 0; I < Menu.GetItems().Num(); ++I)
	{
		DrawItem(Painter, I, { Middle - 215.0, Y });
		Y += 68.0;
	}
}
