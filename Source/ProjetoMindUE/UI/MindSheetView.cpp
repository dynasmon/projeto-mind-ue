#include "Core/MindMath.h"
#include "Core/MindVideo.h"
#include "Data/MindWeaponData.h"
#include "Engine/Engine.h"
#include "Fx/MindEffects.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/EngineVersion.h"
#include "Player/MindHero.h"
#include "RHI.h"
#include "UI/MindInk.h"
#include "UI/MindKeys.h"
#include "UI/MindMenuView.h"
#include "UI/MindPainter.h"
#include "UI/MindSheets.h"

using namespace MindInk;

// A primeira tela, as folhas com abas e o arsenal. As medidas são as do original, para uma página de 1080 linhas.

namespace
{
	/** O arco da primeira tela: onde começa, o tamanho da arte e o centro da rosácea nela. */
	constexpr double ArchLeft = 70.0;
	const FVector2D ArchSize(660.0, 1140.0);
	const FVector2D RoseAt(330.0, 258.0);
	constexpr double RoseSize = 202.0;
	/** Da borda da arte até o vidro. */
	const FVector2D GlassAt(60.0, 100.0);
	constexpr double GlassWide = 540.0;
	constexpr double GlassSpring = 414.8;

	/** As folhas de opções e créditos: margem, painel e a parte dele onde as linhas correm. */
	constexpr double SheetLeft = 150.0;
	constexpr double SheetTop = 301.0;
	constexpr double SheetTall = 631.0;
	constexpr double SheetPad = 40.0;
	constexpr double RowTall = 54.0;
	constexpr double RowStep = 56.0;
	/** As linhas somem aos poucos nesta faixa, em vez de serem cortadas na borda. */
	constexpr double RowFade = 34.0;
	constexpr double SheetHold = SheetTall - 2.0 * SheetPad;

	/** O arsenal: o painel começa pouco depois do meio da tela. */
	constexpr double ArsenalShare = 0.52;
	constexpr double ArsenalRight = 100.0;
	constexpr double CardTall = 88.0;
	constexpr double CardStep = 94.0;

	FLinearColor Warm() { return MindEffects::Hex(TEXT("fff6e4")); }

	/** Quanto se vê de uma linha que começa nesta altura do trecho rolante. */
	double Visibility(double Y, double Tall, double Whole)
	{
		return FMath::Clamp(1.0 + FMath::Min(Y, Whole - Y - Tall) / RowFade, 0.0, 1.0);
	}

	/** Trilho de ferro com a parte cheia; quem quiser põe outra cor por cima antes da moldura. */
	void DrawRail(FMindPainter& Painter, const FVector2D& At, double Wide, double Share, const FLinearColor& Color)
	{
		Painter.Fill(At - FVector2D(0.0, 4.0), { Wide, 8.0 }, MindEffects::Color(0.02, 0.012, 0.016, 0.9));
		Painter.Fill(At - FVector2D(0.0, 3.0), { Wide * Share, 6.0 }, Color);
	}

	FMindText Body(double Size, const FLinearColor& Color, double Anchor = 0.0) { return { .Font = EMindFont::Body, .Size = Size, .Color = Color, .Anchor = Anchor }; }
}

// --- primeira tela ------------------------------------------------------------------------------

/** Uma janela ogival da catedral, aberta sobre a praça. */
void FMindMenuView::DrawMain(FMindPainter& Painter) const
{
	const double Wide = Painter.GetWide();
	const double Tall = Painter.GetTall();
	const FLinearColor Night = MindEffects::Color(0.015, 0.008, 0.012, 0.90);
	Painter.Sweep(FVector2D::ZeroVector, { Wide * 0.60, Tall }, Night, Clear(Night, 0.0));
	Painter.Fill({ 0.0, Tall * 0.72 }, { Wide, Tall * 0.28 }, Black(0.0), Black(0.65));

	// nas janelas mais altas o arco desce um pouco, e os pilares vão sempre até embaixo
	const double Lift = FMath::Max(0.0, (Tall - 1080.0) * 0.30) - 14.0;
	const FVector2D Corner(ArchLeft, Lift);
	const FVector2D Glass(GlassWide, FMath::Max(100.0, Tall - Lift - GlassAt.Y));
	Arcade->SetVectorParameterValue(TEXT("Arch"), FLinearColor(Glass.X, Glass.Y, GlassSpring, 0.84f));
	Painter.Pane(*Arcade, Corner + GlassAt, Glass);
	Painter.Pane(*Medal, Corner + RoseAt - RoseSize * 0.5, FVector2D(RoseSize));
	const double Art = FMath::Min(ArchSize.Y, Tall - Lift);
	Painter.Picture(TEXT("arch"), Corner, { ArchSize.X, Art }, FLinearColor::White, FVector2D::ZeroVector, { 1.0, Art / ArchSize.Y });
	if (const double Rest = Tall - Lift - Art; Rest > 0.0)
	{
		const double Pixel = 1.0 / Painter.GetSize(TEXT("arch")).Y;
		Painter.Picture(TEXT("arch"), Corner + FVector2D(0.0, Art), { ArchSize.X, Rest }, FLinearColor::White, { 0.0, 1.0 - 5.0 * Pixel }, { 1.0, 1.0 - 3.0 * Pixel });
	}

	const double Left = ArchLeft + RoseAt.X - 215.0;
	double Y = Lift + 386.0;
	DrawLogo(Painter, { Left + 215.0, Y });
	Painter.Ornament({ Left + 215.0, Y + 220.0 }, 190.0, true);
	Y += 256.0;
	for (int32 I = 0; I < Menu.GetItems().Num(); ++I)
	{
		DrawItem(Painter, I, { Left, Y });
		Y += 70.0;
	}

	FString Version;
	GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Version, GGameIni);
	const FEngineVersion& Engine = FEngineVersion::Current();
	Painter.Write(FString::Printf(TEXT("Versão %s  ·  Unreal Engine %d.%d"), *Version, Engine.GetMajor(), Engine.GetMinor()), { Wide - 44.0, Tall - 40.0 }, Body(21.0, Clear(Kit().Muted, 0.75), 1.0));
}

/** O nome do jogo, com brasa pulsando por trás das letras. */
void FMindMenuView::DrawLogo(FMindPainter& Painter, const FVector2D& At) const
{
	const FMindPainter::FAt Here(Painter, At);
	const double Half = Painter.Measure(TEXT("Projeto"), EMindFont::Strong, 40.0) * 0.5;
	Painter.Write(TEXT("Projeto"), { 0.0, 26.0 }, { .Font = EMindFont::Strong, .Size = 40.0, .Color = Kit().Gold, .Anchor = 0.5 });
	for (const double Side : { -1.0, 1.0 })
	{
		Painter.Fade({ (Half + 14.0) * Side, 16.0 }, { (Half + 120.0) * Side, 16.0 }, Clear(Kit().Gold, 0.7), Clear(Kit().Gold, 0.0), 1.4);
	}
	constexpr double Size = 178.0;
	const double Ember = 0.5 + 0.5 * FMath::Sin(FApp::GetCurrentTime() * 1.3);
	const FVector2D Base(0.0, 170.0);
	for (const auto& [Edge, Force] : { TPair<double, double>(8.0, 0.10 + 0.07 * Ember), TPair<double, double>(4.0, 0.20 + 0.12 * Ember) })
	{
		Painter.Write(TEXT("Mind"), Base, { .Font = EMindFont::Logo, .Size = Size, .Color = Clear(Kit().Crimson, Force), .Outline = Edge, .OutlineColor = Clear(Kit().Crimson, 1.0), .Anchor = 0.5 });
	}
	Painter.Write(TEXT("Mind"), Base + FVector2D(0.0, 5.0), { .Font = EMindFont::Logo, .Size = Size, .Color = Black(0.7), .Anchor = 0.5 });
	Painter.Write(TEXT("Mind"), Base, { .Font = EMindFont::Logo, .Size = Size, .Color = Kit().Ivory, .Anchor = 0.5 });
}

// --- folhas -------------------------------------------------------------------------------------

void FMindMenuView::AdvanceScroll(double Delta)
{
	if (Shown != EMindMenu::Options)
	{
		return;
	}
	const TArray<FMindMenuItem>& Items = Menu.GetItems();
	const int32 Rows = Items.Last().Line;
	const double Most = FMath::Max(0.0, Rows * RowStep - SheetHold);
	// a marcada fica longe da borda: dá para ver a próxima
	const double Top = FMath::Min(Menu.GetMarked().Line, Rows - 1) * RowStep;
	const double Want = FMath::Clamp(Scrolled, FMath::Min(Top + RowStep * 2.0 - SheetHold, Most), FMath::Max(0.0, Top - RowStep));
	Scrolled = MindMath::Approach(Scrolled, FMath::Clamp(Want, 0.0, Most), 16.0, Delta);
}

/** Abas com um rubi embaixo da aberta. À direita, as teclas que trocam. */
void FMindMenuView::DrawTabs(FMindPainter& Painter, const FVector2D& At) const
{
	constexpr double Tall = 70.0;
	constexpr double Size = 34.0;
	double X = At.X;
	for (int32 I = 0; I < Menu.GetTabs().Num(); ++I)
	{
		const FString& Name = Menu.GetTabs()[I];
		const double Wide = Painter.Measure(Name, EMindFont::Strong, Size);
		const bool bOpen = I == Menu.GetTab();
		Menu.GetTabAreas()[I] = FBox2D(Painter.Locate({ X - 14.0, At.Y }), Painter.Locate({ X + Wide + 14.0, At.Y + Tall }));
		Painter.Write(Name, { X, At.Y + 47.0 }, { .Font = EMindFont::Strong, .Size = Size, .Color = bOpen ? Kit().Ivory : Kit().Muted });
		if (bOpen)
		{
			const FVector2D Heart(X + Wide * 0.5, At.Y + Tall - 6.0);
			for (const double Side : { -1.0, 1.0 })
			{
				Painter.Fade(Heart + FVector2D(12.0 * Side, 0.0), Heart + FVector2D((Wide * 0.5 + 14.0) * Side, 0.0), Clear(Kit().Gold, 0.9), Clear(Kit().Gold, 0.0), 1.6);
			}
			Painter.Picture(TEXT("gem_on"), Heart - 16.0, FVector2D(32.0));
		}
		X += Wide + 46.0;
	}
	for (const FString& Key : { MindKeys::GetLabel(bPad ? EKeys::Gamepad_LeftShoulder : EKeys::Q), MindKeys::GetLabel(bPad ? EKeys::Gamepad_RightShoulder : EKeys::E) })
	{
		const double Wide = Painter.GetKeyWidth(Key, 17.0, 26.0);
		Painter.Key(Key, { X, At.Y + 23.0 }, { Wide, 26.0 }, 17.0, 0.7);
		X += Wide + 6.0;
	}
}

/** Uma linha de opção: o nome à esquerda e, à direita, a chave, a lista, o controle deslizante ou a tecla (scripts/ui/setting_row.gd). */
void FMindMenuView::DrawRow(FMindPainter& Painter, int32 Index, const FVector2D& At, double Wide) const
{
	FMindMenuItem& Item = Menu.GetItems()[Index];
	const FMindRow& Row = *Item.Row;
	const double Lit = Glow[Index];
	Item.Area = FBox2D(Painter.Locate(At), Painter.Locate(At + FVector2D(Wide, RowTall)));
	const FMindPainter::FAt Here(Painter, At);
	constexpr double Middle = RowTall * 0.5;
	constexpr double Base = Middle + 9.0;
	if (Lit > 0.0)
	{
		Painter.Sweep(FVector2D::ZeroVector, { Wide, RowTall }, Clear(Kit().Crimson, 0.42 * Lit), Clear(Kit().Crimson, 0.04 * Lit));
		for (const double Edge : { 0.0, RowTall })
		{
			Painter.Fade({ 0.0, Edge }, { Wide, Edge }, Clear(Kit().Gold, 0.7 * Lit), Clear(Kit().Gold, 0.0), 1.3);
		}
	}
	else
	{
		Painter.Fade({ 0.0, RowTall }, { Wide, RowTall }, Clear(Kit().Gold, 0.14), Clear(Kit().Gold, 0.0), 1.0);
	}
	Painter.Lozenge({ 14.0, Middle }, 4.0 + Lit, 6.0 + 2.0 * Lit, Mix(Clear(Kit().Gold, 0.45), Kit().CrimsonHot, Lit));
	Painter.Write(Item.Label, { 34.0, Base }, Body(28.0, Mix(Kit().Text, Warm(), Lit)));

	const double End = Wide - 18.0;
	const FLinearColor Hot = Mix(Kit().Gold, Kit().CrimsonHot, Lit);
	const auto Value = [&](const FString& Text, double X, double Size, double Anchor, const FLinearColor& Color) { Painter.Write(Text, { X, Base - 1.0 }, { .Font = EMindFont::Bold, .Size = Size, .Color = Color, .Anchor = Anchor }); };
	switch (Row.Kind)
	{
	case EMindSettingKind::Toggle:
	{
		const bool bOn = Row.Read() > 0.5;
		Painter.Picture(bOn ? TEXT("gem_on") : TEXT("gem_off"), { End - 50.0, Middle - 24.0 }, FVector2D(48.0));
		Value(bOn ? TEXT("Ligado") : TEXT("Desligado"), End - 58.0, 25.0, 1.0, bOn ? Kit().Ivory : Kit().Muted);
		break;
	}
	case EMindSettingKind::Choice:
	{
		constexpr double Room = FMindRow::Track + 20.0;
		Value(Row.Names[FMath::Clamp(FMath::RoundToInt32(Row.Read()), 0, Row.Names.Num() - 1)], End - Room * 0.5, 26.0, 0.5, Kit().Ivory);
		for (const double Side : { -1.0, 1.0 })
		{
			const FVector2D Tip(Side < 0.0 ? End - Room + 8.0 : End - 8.0, Middle);
			// duas metades: o recuo da seta não deixa enchê-la a partir do meio
			for (const double Half : { -8.0, 8.0 })
			{
				Painter.Shape({ Tip + FVector2D(9.0 * Side, 0.0), Tip + FVector2D(-5.0 * Side, Half), Tip + FVector2D(-Side, 0.0) }, Hot);
			}
		}
		break;
	}
	case EMindSettingKind::Slider:
	{
		const FVector2D Start(Wide - FMindRow::Track - FMindRow::TrackEnd, Middle);
		const double Share = Row.GetShare();
		DrawRail(Painter, Start, FMindRow::Track, Share, Mix(Kit().Crimson, Kit().CrimsonHot, Lit));
		Painter.Frame(TEXT("bar"), Start - FVector2D(15.0, 9.3), { FMindRow::Track + 30.0, 18.6 }, 34.0, 0.62);
		const double Gem = 36.0 + 6.0 * Lit;
		Painter.Picture(TEXT("gem_on"), Start + FVector2D(FMindRow::Track * Share, 0.0) - Gem * 0.5, FVector2D(Gem));
		Value(Row.Show(), End, 26.0, 1.0, Kit().Ivory);
		break;
	}
	case EMindSettingKind::Bind:
	{
		const bool bListens = Menu.IsListening() && Index == Menu.GetMarkedIndex();
		const FString Key = Row.Show();
		const FMindMouseGlyph* Mouse = bListens ? nullptr : Kit().Mouse.Find(FName(Key));
		const FString Text = bListens ? FString(TEXT("Pressione uma tecla…")) : Mouse ? Mouse->Label.ToString() : Key;
		const double Aside = Mouse ? 26.0 : 0.0;
		const double Room = FMath::Max(74.0, Painter.Measure(Text, EMindFont::Bold, 23.0) + 34.0 + Aside);
		const FVector2D Corner(End - Room, Middle - 20.0);
		const double Pulse = 0.5 + 0.5 * FMath::Sin(FApp::GetCurrentTime() * 8.0);
		const FLinearColor Top = bListens ? Clear(Kit().Crimson, 0.35 + 0.4 * Pulse) : MindEffects::Color(0.075, 0.055, 0.060, 0.92);
		Painter.Fill(Corner + 3.0, FVector2D(Room, 40.0) - 6.0, Top, Darker(Top, 0.45));
		Painter.Frame(TEXT("key"), Corner, { Room, 40.0 }, 14.0, 1.0);
		Value(Text, Corner.X + Aside + (Room - Aside) * 0.5, 23.0, 0.5, Kit().Ivory);
		if (Mouse)
		{
			Painter.Key(Key, Corner + FVector2D(11.0, 7.0), { 26.0, 26.0 }, 20.0);
		}
		break;
	}
	}
}

void FMindMenuView::DrawOptions(FMindPainter& Painter) const
{
	const double Wide = Painter.GetWide() - 2.0 * SheetLeft;
	Painter.Write(TEXT("Opções"), { SheetLeft, 139.0 }, { .Font = EMindFont::Logo, .Size = 88.0, .Color = Kit().Ivory });
	Painter.Ornament({ SheetLeft + 75.0, 191.0 }, Wide - 75.0);
	DrawTabs(Painter, { SheetLeft, 221.0 });
	Painter.Panel({ SheetLeft, SheetTop }, { Wide, SheetTall }, 0.74, false);

	TArray<FMindMenuItem>& Items = Menu.GetItems();
	const double Before = Painter.Alpha;
	const int32 Rows = Items.Last().Line;
	for (int32 I = 0; I < Rows; ++I)
	{
		const double Y = I * RowStep - Scrolled;
		const double Seen = Visibility(Y, RowTall, SheetHold);
		// a que não se vê também não se clica
		Items[I].Area = FBox2D(ForceInit);
		if (Seen > 0.0)
		{
			Painter.Alpha = Before * Seen;
			DrawRow(Painter, I, { SheetLeft + 66.0, SheetTop + SheetPad + Y }, Wide - 126.0);
		}
	}
	Painter.Alpha = Before;
	if (const double Whole = Rows * RowStep; Whole > SheetHold)
	{
		// quanto falta para cima e para baixo
		const FVector2D Rail(SheetLeft + Wide - 38.0, SheetTop + SheetPad);
		Painter.Fill(Rail, { 4.0, SheetHold }, Clear(Kit().Gold, 0.12));
		Painter.Fill(Rail + FVector2D(0.0, SheetHold * Scrolled / Whole), { 4.0, SheetHold * SheetHold / Whole }, Clear(Kit().Gold, 0.55));
	}

	const FMindMenuItem& Marked = Menu.GetMarked();
	Painter.Write(Marked.Row ? Marked.Row->Hint : FString(), { SheetLeft, 968.0 }, Body(25.0, Kit().Gold));
	const FIntPoint Window = GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
	Painter.Write(FString::Printf(TEXT("%s  ·  %d×%d (3D %.0f%%)  ·  %.0f FPS"), *GRHIAdapterName, Window.X, Window.Y, MindVideo::GetImageScale() * 100.0, Fps), { SheetLeft + Wide, 1026.0 }, Body(22.0, Clear(Kit().Muted, 0.9), 1.0));
	DrawItem(Painter, Rows, { SheetLeft, 992.0 }, 250.0, false);
	DrawItem(Painter, Rows + 1, { SheetLeft + 270.0, 992.0 }, 400.0, false);
}

void FMindMenuView::DrawCredits(FMindPainter& Painter)
{
	const double Wide = Painter.GetWide() - 2.0 * SheetLeft;
	constexpr double Top = 221.0;
	constexpr double Tall = 760.0;
	constexpr double Pad = 46.0;
	constexpr double Hold = Tall - 2.0 * Pad;
	Painter.Write(TEXT("Créditos"), { SheetLeft, 139.0 }, { .Font = EMindFont::Logo, .Size = 88.0, .Color = Kit().Ivory });
	Painter.Ornament({ SheetLeft + 75.0, 191.0 }, Wide - 75.0);
	Painter.Panel({ SheetLeft, Top }, { Wide, Tall }, 0.74, false);

	const double Before = Painter.Alpha;
	const double Start = Menu.GetRolled();
	double Y = 0.0;
	const auto Write = [&](const FString& Text, double Line, EMindFont Font, double Size, const FLinearColor& Color)
	{
		const double At = Y - Start;
		if (const double Seen = Visibility(At, Line, Hold); Seen > 0.0)
		{
			Painter.Alpha = Before * Seen;
			Painter.Write(Text, { SheetLeft + 76.0, Top + Pad + At + Line * 0.5 + Size * 0.33 }, { .Font = Font, .Size = Size, .Color = Color });
		}
		Y += Line;
	};
	for (const FMindCreditLine& Line : MindSheets::GetCredits())
	{
		if (Line.Style == TEXT("#"))
		{
			Y += 18.0;
			Write(Line.Text.ToString(), 54.0, EMindFont::Strong, 36.0, Kit().Gold);
			continue;
		}
		for (const FString& Part : Painter.Wrap(Line.Text.ToString(), EMindFont::Body, 26.0, Wide - 150.0))
		{
			Write(Part, 34.0, EMindFont::Body, 26.0, Kit().Text);
		}
		Y += 6.0;
	}
	Painter.Alpha = Before;
	// não passa do fim
	Menu.Roll(FMath::Min(0.0, FMath::Max(0.0, Y - Hold) - Start));
	const FVector2D Rail(SheetLeft + Wide - 38.0, Top + Pad);
	Painter.Fill(Rail, { 4.0, Hold }, Clear(Kit().Gold, 0.12));
	Painter.Fill(Rail + FVector2D(0.0, Hold * Start / Y), { 4.0, Hold * Hold / Y }, Clear(Kit().Gold, 0.55));
	DrawItem(Painter, 0, { SheetLeft, 992.0 }, 250.0, false);
	Painter.Write(bPad ? TEXT("Direcional sobe e desce") : TEXT("Setas ou roda sobem e descem"), { SheetLeft + Wide, 1026.0 }, Body(22.0, Clear(Kit().Muted, 0.9), 1.0));
}

// --- arsenal ------------------------------------------------------------------------------------

void FMindMenuView::DrawArsenal(FMindPainter& Painter) const
{
	const double Page = Painter.GetWide();
	{
		// a noite engole a direita da tela, de alto a baixo
		const FMindPainter::FAt Whole(Painter, { 0.0, -Painter.GetPageTop() });
		const FLinearColor Night = MindEffects::Color(0.018, 0.009, 0.013);
		const double Tall = Painter.GetTall();
		const double From = Page * 0.38;
		const double Knee = Page * (0.38 + 0.62 * 0.24);
		Painter.Sweep({ From, 0.0 }, { Knee - From, Tall }, Clear(Night, 0.0), Clear(Night, 0.84));
		Painter.Sweep({ Knee, 0.0 }, { Page - Knee, Tall }, Clear(Night, 0.84), Clear(Night, 0.95));
	}
	const double Left = Page * ArsenalShare;
	const double Wide = Page - ArsenalRight - Left;
	Painter.Write(TEXT("Arsenal"), { Left, 100.0 }, { .Font = EMindFont::Logo, .Size = 72.0, .Color = Kit().Ivory });
	Painter.Ornament({ Left + 75.0, 138.0 }, Wide - 75.0);
	DrawTabs(Painter, { Left, 158.0 });

	const TArray<FMindMenuItem>& Items = Menu.GetItems();
	const int32 Back = Items.Num() - 1;
	double Y = 234.0;
	if (Menu.GetTab() == 0)
	{
		const double Half = (Wide - 12.0) * 0.5;
		DrawClassCard(Painter, 0, { Left, Y }, Half);
		DrawClassCard(Painter, 1, { Left + Half + 12.0, Y }, Half);
		Y += 92.0;
		for (int32 I = 2; I < Back; ++I)
		{
			DrawWeaponCard(Painter, I, { Left, Y }, Wide);
			Y += CardStep;
		}
		Painter.Write(Note.Title, { Left, Y + 39.0 }, { .Font = EMindFont::Strong, .Size = 36.0, .Color = Kit().Ivory });
		double Row = Y + 82.0;
		for (const FString& Line : Painter.Wrap(Note.Text, EMindFont::Body, 24.0, Wide))
		{
			Painter.Write(Line, { Left, Row }, Body(24.0, Kit().Text));
			Row += 31.0;
		}
		DrawBars(Painter, { Left, Y + 149.0 }, Wide);
		DrawSpells(Painter, { Left, Y + 221.0 }, Wide);
	}
	else
	{
		for (int32 I = 0; I < Back; ++I)
		{
			DrawRow(Painter, I, { Left, Y }, Wide);
			Y += RowStep;
		}
	}
	DrawItem(Painter, Back, { Left, 1010.0 }, 250.0, false);
	Painter.Write(bPad ? TEXT("Direcional direito gira") : TEXT("Arraste para girar"), { 110.0, 1018.0 }, { .Font = EMindFont::Title, .Size = 25.0, .Color = Clear(Kit().Gold, 0.85), .Outline = 2.0, .OutlineColor = Black(0.6) });
}

/** Brasão de uma classe no alto do arsenal. */
void FMindMenuView::DrawClassCard(FMindPainter& Painter, int32 Index, const FVector2D& At, double Wide) const
{
	FMindMenuItem& Item = Menu.GetItems()[Index];
	const EMindHeroClass Class = static_cast<EMindHeroClass>(Item.Value);
	const bool bMine = Hero.GetHeroClass() == Class;
	const double Lit = Glow[Index];
	constexpr double Tall = 86.0;
	Item.Area = FBox2D(Painter.Locate(At), Painter.Locate(At + FVector2D(Wide, Tall)));
	const FMindPainter::FAt Here(Painter, At);
	const FLinearColor Top = Mix(MindEffects::Color(0.045, 0.030, 0.036, 0.88), MindEffects::Color(0.12, 0.05, 0.06, 0.94), Lit);
	Painter.Plate(TEXT("card"), FVector2D::ZeroVector, { Wide, Tall }, 26.0, 6.0, 11.0, Top, bMine ? Clear(Darker(Kit().Crimson, 0.35), 0.92) : Top, Mix(MindEffects::Color(0.78, 0.76, 0.78), FLinearColor::White, FMath::Max(Lit, bMine ? 0.55 : 0.0)));
	const FLinearColor Ink = Mix(Kit().Muted, Kit().Ivory, bMine ? 1.0 : Lit);
	Painter.Picture(Class == EMindHeroClass::Mage ? TEXT("icon_classe_mago") : TEXT("icon_classe_guerreiro"), { 20.0, Tall * 0.5 - 28.0 }, FVector2D(56.0), Ink);
	Painter.Write(Item.Label, { 90.0, 41.0 }, { .Font = EMindFont::Strong, .Size = 34.0, .Color = Ink });
	Painter.Write(bMine ? TEXT("Classe atual") : TEXT("Trocar"), { 90.0, 67.0 }, Body(22.0, bMine ? Kit().Gold : Kit().Muted));
}

/** Uma arma, com a imagem do modelo dela. As pistolas vestem ou despem os coldres. */
void FMindMenuView::DrawWeaponCard(FMindPainter& Painter, int32 Index, const FVector2D& At, double Wide) const
{
	FMindMenuItem& Item = Menu.GetItems()[Index];
	const bool bGuns = Item.Choice == EMindChoice::Holster;
	const TArray<FName> Arsenal = Hero.GetArsenal();
	// a classe pode ter mudado neste quadro, e a folha ainda é da outra
	const UMindWeaponData* Weapon = !bGuns && Arsenal.IsValidIndex(Item.Value) ? &MindData::Weapon(Arsenal[Item.Value]) : nullptr;
	const bool bMine = bGuns ? Hero.HasPistols() : Weapon == &Hero.GetWeapon();
	const double Lit = Glow[Index];
	Item.Area = FBox2D(Painter.Locate(At), Painter.Locate(At + FVector2D(Wide, CardTall)));
	const FMindPainter::FAt Here(Painter, At);
	const FLinearColor Top = Mix(MindEffects::Color(0.045, 0.030, 0.036, 0.88), MindEffects::Color(0.10, 0.045, 0.055, 0.92), Lit);
	Painter.Plate(TEXT("card"), FVector2D::ZeroVector, { Wide, CardTall }, 26.0, 6.0, 11.0, Top, bMine ? Clear(Darker(Kit().Crimson, 0.45), 0.85) : Top, Mix(MindEffects::Color(0.78, 0.76, 0.78), FLinearColor::White, Lit));
	if (Lit > 0.01)
	{
		Painter.Picture(TEXT("dagger"), { -78.0 + 12.0 * Lit, CardTall * 0.5 - 17.5 }, { 80.0, 35.0 }, White(Lit));
	}
	if (const FName Picture = bGuns ? FName(TEXT("pistols")) : Weapon ? Weapon->Id : NAME_None; Picture != NAME_None)
	{
		const FVector2D Size = Painter.GetSize(Picture);
		const double Tall = CardTall - 22.0;
		const double Long = Tall * Size.X / Size.Y;
		Painter.Picture(Picture, { Wide - Long - 26.0, 11.0 }, { Long, Tall });
	}
	Painter.Picture(bMine ? TEXT("gem_on") : TEXT("gem_off"), { 12.0, CardTall * 0.5 - 20.0 }, FVector2D(40.0));
	Painter.Write(Item.Label, { 62.0, 41.0 }, { .Font = EMindFont::Strong, .Size = 33.0, .Color = Kit().Ivory });
	const FString Kind = Weapon ? Weapon->KindLabel.ToString() : FString(TEXT("Coldres nas coxas"));
	Painter.Write(bMine ? TEXT("Equipada  ·  ") + Kind : Kind, { 62.0, 69.0 }, Body(24.0, bMine ? Kit().Gold : Kit().Muted));
}

/** Dano, alcance, velocidade e impacto, com o que se ganha ou perde em relação à arma em punho. */
void FMindMenuView::DrawBars(FMindPainter& Painter, const FVector2D& At, double Wide) const
{
	const TArray<double> Mine = Note.Spells ? MindArsenal::GetBars(Hero.GetWeapon()) : Note.Bars;
	for (int32 I = 0; I < Note.Bars.Num(); ++I)
	{
		const FVector2D Here = At + FVector2D((I % 2) * (Wide * 0.5 + 10.0), 14.0 + (I / 2) * 32.0);
		Painter.Write(MindArsenal::BarNames[I], Here + FVector2D(0.0, 8.0), Body(24.0, Kit().Text));
		const FVector2D Rail = Here + FVector2D(124.0, 0.0);
		const double Long = Wide * 0.5 - 154.0;
		const double Value = FMath::Clamp(Bars[I], 0.0, 1.0);
		const double Old = FMath::Clamp(Mine[I], 0.0, 1.0);
		DrawRail(Painter, Rail, Long, Value, Kit().Ivory);
		if (FMath::Abs(Value - Old) > 0.01)
		{
			Painter.Fill(Rail + FVector2D(Long * FMath::Min(Value, Old), -3.0), { Long * FMath::Abs(Value - Old), 6.0 }, Value > Old ? Kit().Moss : Kit().Crimson);
		}
		Painter.Frame(TEXT("bar"), Rail - FVector2D(16.0, 9.9), { Long + 32.0, 19.8 }, 34.0, 0.66);
	}
}

/** As quatro habilidades da arma marcada, com ícone, tecla e nome. */
void FMindMenuView::DrawSpells(FMindPainter& Painter, const FVector2D& At, double Wide) const
{
	if (!Note.Spells)
	{
		return;
	}
	const FLinearColor Tint = Note.Spells->HeroClass == EMindHeroClass::Mage ? Note.Spells->Color : MindEffects::Hex(TEXT("e8485c"));
	const TCHAR* const Actions[] = { TEXT("Skill1"), TEXT("Skill2"), TEXT("Skill3"), TEXT("SkillQ") };
	const double Room = Wide / 4.0;
	for (int32 I = 0; I < 4; ++I)
	{
		const FMindPainter::FAt Here(Painter, At + FVector2D(Room * (I + 0.5), 26.0));
		constexpr double Half = 31.0;
		Painter.Lozenge(FVector2D::ZeroVector, Half, Half, MindEffects::Color(0.05, 0.022, 0.030, 0.92));
		Painter.Line({ { 0.0, -Half }, { Half, 0.0 }, { 0.0, Half }, { -Half, 0.0 }, { 0.0, -Half } }, [&](double) { return Clear(Tint, 0.75); }, 1.6);
		Painter.Picture(MindArsenal::GetSkillIcon(*Note.Spells, I), FVector2D(-17.0), FVector2D(34.0), Kit().Ivory);
		const FString Key = MindKeys::GetLabel(Actions[I], bPad);
		Painter.Key(Key, { 20.0, -28.0 }, { Painter.GetKeyWidth(Key, 16.0, 22.0), 22.0 }, 16.0);
		const FString Name = MindArsenal::GetSkillName(*Note.Spells, I);
		double Size = 20.0;
		while (Size > 14.0 && Painter.Measure(Name, EMindFont::Body, Size) > Room - 8.0)
		{
			Size -= 1.0;
		}
		Painter.Write(Name, { 0.0, 52.0 }, Body(Size, Kit().Text, 0.5));
	}
}
