#pragma once

#include "CoreMinimal.h"

class AMindHero;
class FMindPainter;
enum class EMindHeroClass : uint8;

/** As lições do treino, no alto à esquerda: quatro por vez; a cumprida se risca, some e dá lugar à próxima (scripts/ui/hud.gd). */
class FMindLessonBoard : public TSharedFromThis<FMindLessonBoard>
{
public:
	explicit FMindLessonBoard(AMindHero& InHero) : Hero(InHero) {}
	/** Passa a ouvir as lições. */
	void Listen();

	void Advance(double Delta);
	void Draw(FMindPainter& Painter) const;

	/** As que estão à mostra, de cima para baixo. */
	TArray<FName> GetShown() const;

	/** Mostra os botões do controle no lugar das teclas. */
	bool bPad = false;

private:
	struct FRow
	{
		FName Id;
		FString Text;
		/** Segundos desde que foi cumprida; negativo enquanto não. */
		double DoneAge = -1.0;
		/** Em que linha está, a caminho da dela. */
		double Line = 0.0;
		double Alpha = 0.0;
	};

	/** Só no treino, e se a opção deixar. */
	bool IsOn() const;
	void HandleDone(FName Id);
	/** Completa as linhas com as próximas por fazer. */
	void Fill();
	void Restart();
	void DrawRow(FMindPainter& Painter, const FRow& Row) const;

	AMindHero& Hero;
	TArray<FRow> Rows;
	EMindHeroClass Class = {};
};
