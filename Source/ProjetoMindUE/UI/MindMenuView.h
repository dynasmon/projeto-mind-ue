#pragma once

#include "UI/MindArsenal.h"
#include "UI/MindMenu.h"
#include "UObject/StrongObjectPtr.h"

class AMindHero;
class FMindPainter;
class UMaterialInstanceDynamic;

/** Uma conta da partida, na tela de resultado. */
struct FMindTally
{
	FString Name;
	FString Value;
	/** Classificação de 1 a 7, se o valor for uma letra. */
	int32 Rank = 0;
};

/**
 * Desenha as telas: o que cada uma tem está em FMindMenu. Pausa, resultado e portões em MindMenuView.cpp (scripts/ui/pause_menu.gd, result_menu.gd e gate_menu.gd);
 * a primeira tela, as opções, os créditos e o arsenal em MindSheetView.cpp (main_menu.gd, options_menu.gd, credits_screen.gd e inventory_menu.gd).
 */
class FMindMenuView
{
public:
	FMindMenuView(AMindHero& InHero, FMindMenu& InMenu);

	/** A cada quadro, também sem nenhuma tela: a próxima abre do começo. */
	void Advance(double Delta);
	void Draw(FMindPainter& Painter);

	/** As contas da última partida, na ordem em que aparecem. */
	static TArray<FMindTally> ReadResult(const AMindHero& Hero);
	/** O recorde de um portão, como aparece na escolha. */
	static FString ReadRecord(int32 Level);

	bool bPad = false;
	/** Para o rodapé das opções. */
	double Fps = 0.0;
	/** Menos que 1 enquanto a tela se apaga e a luta começa por trás dela. */
	double Presence = 1.0;

private:
	/** A tela pode ter mudado entre o último avanço e o desenho. */
	void Follow();
	/** Leva a folha até a linha marcada. */
	void AdvanceScroll(double Delta);

	void DrawBackdrop(FMindPainter& Painter, double Strength) const;
	void DrawItem(FMindPainter& Painter, int32 Index, const FVector2D& At, double Wide = 430.0, bool bLarge = true) const;
	void DrawPause(FMindPainter& Painter) const;
	void DrawGates(FMindPainter& Painter) const;
	void DrawGate(FMindPainter& Painter, int32 Level, const FVector2D& At) const;
	void DrawTurn(FMindPainter& Painter, int32 Index, const FVector2D& At, FName Icon, const FString& Name) const;
	void DrawResult(FMindPainter& Painter) const;

	void DrawMain(FMindPainter& Painter) const;
	void DrawLogo(FMindPainter& Painter, const FVector2D& At) const;
	void DrawTabs(FMindPainter& Painter, const FVector2D& At) const;
	void DrawRow(FMindPainter& Painter, int32 Index, const FVector2D& At, double Wide) const;
	void DrawOptions(FMindPainter& Painter) const;
	void DrawCredits(FMindPainter& Painter);
	void DrawArsenal(FMindPainter& Painter) const;
	void DrawClassCard(FMindPainter& Painter, int32 Index, const FVector2D& At, double Wide) const;
	void DrawWeaponCard(FMindPainter& Painter, int32 Index, const FVector2D& At, double Wide) const;
	void DrawBars(FMindPainter& Painter, const FVector2D& At, double Wide) const;
	void DrawSpells(FMindPainter& Painter, const FVector2D& At, double Wide) const;

	AMindHero& Hero;
	FMindMenu& Menu;
	TStrongObjectPtr<UMaterialInstanceDynamic> Backdrop;
	TStrongObjectPtr<UMaterialInstanceDynamic> Medal;
	TStrongObjectPtr<UMaterialInstanceDynamic> Arcade;
	TArray<TStrongObjectPtr<UMaterialInstanceDynamic>> Panes;

	EMindMenu Shown = EMindMenu::None;
	int32 Tab = 0;
	/** Segundos desde que a tela abriu, e em quantos ela aparece. */
	double Age = 0.0;
	double FadeTime = 0.16;
	/** Segundos desde que o jogo chegou à primeira tela: a rosácea dela não se acende de novo ao voltar das opções. */
	double MainAge = 0.0;
	/** Quanto cada opção está acesa. */
	TArray<double> Glow;
	/** Pedras acesas de cada medida do portão. */
	TArray<double> Stones;
	/** Quanto a folha de opções já subiu. */
	double Scrolled = 0.0;
	/** A última classe ou arma marcada no arsenal, e as barras a caminho das dela. */
	FMindArsenalNote Note;
	double Bars[4] = {};
};
