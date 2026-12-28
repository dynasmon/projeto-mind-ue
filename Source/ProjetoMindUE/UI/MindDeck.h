#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

class AMindEnemy;
class AMindHero;
class FMindPainter;
class UMaterialInstanceDynamic;

/** Uma linha da folha de controles. */
struct FMindControl
{
	FString Text;
	TArray<FString> Keys;
};

/**
 * Painéis presos à tela: mira, habilidades, especial, estilo, arma, vida, horda e chefe (scripts/ui/hud.gd).
 * `Advance` cuida do que se move; parado, tudo congela junto com a luta. As medidas são as do original, para 1080 linhas.
 */
class FMindDeck : public TSharedFromThis<FMindDeck>
{
public:
	explicit FMindDeck(AMindHero& InHero);
	/** Passa a ouvir o combate, a horda e a partida. */
	void Listen();

	void Advance(double Delta);
	void Draw(FMindPainter& Painter) const;

	/** O anúncio que está na tela, ou nada. */
	FString GetSpeech() const { return SpeechAge < SpeechTime ? SpeechTitle : FString(); }

	/** O que cada tecla faz, no aparelho em uso. */
	/** As habilidades mudam com a classe e a arma. */
	static TArray<FMindControl> GetControls(const AMindHero& Hero, bool bPad);

	/** Mostra os nomes dos botões do controle no lugar das teclas. */
	bool bPad = false;
	/** A folha de controles aparece no treino. */
	bool bShowHelp = true;

private:
	/** Quatro habilidades e a esquiva, na ordem da barra. */
	static constexpr int32 SlotCount = 5;
	static constexpr int32 DashSlot = 4;
	struct FSlot
	{
		double Flash = 0.0;
		double Denied = 0.0;
		double Before = 0.0;
	};

	void Say(const FString& Title, const FString& Text, double Time = 2.8);
	/** Nada da partida anterior continua na tela. */
	void Reset();
	double GetCooldown(int32 Slot) const;
	bool IsFight() const;
	/** De 0 a 1, no ritmo pedido. */
	static double Beat(double Rate);

	void AdvanceStyle(double Delta);
	void AdvanceHorde(double Delta);

	void DrawVeil(FMindPainter& Painter) const;
	void DrawAim(FMindPainter& Painter) const;
	void DrawSlot(FMindPainter& Painter, int32 Index, const FVector2D& At) const;
	void DrawSpecial(FMindPainter& Painter, const FVector2D& At) const;
	void DrawStyle(FMindPainter& Painter) const;
	void DrawWeapon(FMindPainter& Painter) const;
	void DrawStarter(FMindPainter& Painter) const;
	void DrawLife(FMindPainter& Painter) const;
	void DrawHelp(FMindPainter& Painter) const;
	void DrawHorde(FMindPainter& Painter) const;
	void DrawSpeech(FMindPainter& Painter) const;
	void DrawBoss(FMindPainter& Painter) const;

	AMindHero& Hero;
	TStrongObjectPtr<UMaterialInstanceDynamic> Rosace;

	FSlot Slots[SlotCount];
	double AimHit = 0.0;
	double AimKill = 0.0;
	double AimGap = 6.0;
	double Filled = 0.0;
	double Full = 0.0;
	double SpecialDenied = 0.0;
	double SpecialPop = 0.0;
	double StyleAlpha = 0.0;
	double HitPunch = 0.0;
	double RankPunch = 0.0;
	double Petals = 0.0;
	int32 Hits = 0;
	double WeaponPop = 0.0;
	double Starter = 0.0;
	/** Vida que acabou de sair, susto do golpe e brilho da cura. */
	double Chip = 1.0;
	double Hurt = 0.0;
	double Healed = 0.0;
	double Veil = 0.0;

	FString SpeechTitle;
	FString SpeechText;
	double SpeechAge = 0.0;
	double SpeechTime = 0.0;
	double LeftPop = 0.0;
	int32 LastLeft = 0;
	int32 Counted = 0;

	TWeakObjectPtr<AMindEnemy> Boss;
	double BossChip = 1.0;
	double BossAlpha = 0.0;
};
