#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

class AMindHero;
class FMindMenu;
class FMindPainter;
class UMaterialInstanceDynamic;
enum class EMindMenu : uint8;
struct FMindMenuItem;

/** Uma conta da partida, na tela de resultado. */
struct FMindTally
{
	FString Name;
	FString Value;
	/** Classificação de 1 a 7, se o valor for uma letra. */
	int32 Rank = 0;
};

/** Desenha a pausa, a escolha do portão e o resultado (scripts/ui/pause_menu.gd, gate_menu.gd e result_menu.gd). */
class FMindMenuView
{
public:
	FMindMenuView(AMindHero& InHero, FMindMenu& InMenu);

	void Advance(double Delta);
	void Draw(FMindPainter& Painter);

	/** As contas da última partida, na ordem em que aparecem. */
	static TArray<FMindTally> ReadResult(const AMindHero& Hero);

	bool bPad = false;

private:
	/** A tela pode ter mudado entre o último avanço e o desenho. */
	void Follow();
	void DrawBackdrop(FMindPainter& Painter, double Strength) const;
	void DrawItem(FMindPainter& Painter, int32 Index, const FVector2D& At, double Wide = 430.0, bool bLarge = true) const;
	void DrawPause(FMindPainter& Painter) const;
	void DrawGates(FMindPainter& Painter) const;
	void DrawGate(FMindPainter& Painter, int32 Level, const FVector2D& At) const;
	void DrawTurn(FMindPainter& Painter, int32 Index, const FVector2D& At, FName Icon, const FString& Name) const;
	void DrawResult(FMindPainter& Painter) const;

	AMindHero& Hero;
	FMindMenu& Menu;
	TStrongObjectPtr<UMaterialInstanceDynamic> Backdrop;
	TStrongObjectPtr<UMaterialInstanceDynamic> Medal;
	TArray<TStrongObjectPtr<UMaterialInstanceDynamic>> Panes;

	EMindMenu Shown;
	/** Segundos desde que a tela abriu. */
	double Age = 0.0;
	/** Quanto cada opção está acesa. */
	TArray<double> Glow;
	/** Pedras acesas de cada medida do portão. */
	TArray<double> Stones;
};
