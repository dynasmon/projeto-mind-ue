#pragma once

#include "Fonts/SlateFontInfo.h"
#include "GameFramework/HUD.h"
#include "MindHud.generated.h"

class AMindHero;
class AMindPlayerController;
class UFont;
class UMindLoading;
class UTexture2D;

/** Interface mínima da Fase 3: vida, recargas, acertos, quadros por segundo e controles. As telas do original entram na Fase 7. */
UCLASS()
class PROJETOMINDUE_API AMindHud : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void DrawHUD() override;

private:
	enum class EFont : uint8 { Number, Body, Title, Logo };

	void DrawLife(const AMindHero& Hero, double Real);
	void DrawSkills(const AMindHero& Hero);
	void DrawCombo(const AMindHero& Hero, double Real);
	void DrawTargets(const AMindHero& Hero);
	void DrawAim(const AMindHero& Hero, double Real);
	void DrawBlood(const AMindHero& Hero, double Real);
	void DrawFallen(const AMindHero& Hero, double Real);
	void DrawHelp();
	void DrawLoading(const UMindLoading& Loading);
	void CountFrames(double Real);

	/** Medidas para uma tela de 1080 linhas. `Anchor`: 0 à esquerda, 0,5 no meio, 1 à direita. */
	void Write(const FString& Text, FVector2D At, EFont Font, double Size, const FLinearColor& Color, double Anchor = 0.0);
	void Fill(FVector2D At, FVector2D Size, const FLinearColor& Color);
	/** `FromU` e `ToU`: o trecho da imagem na horizontal. */
	void Picture(const UTexture2D& Texture, FVector2D At, FVector2D Size, const FLinearColor& Color, double FromU = 0.0, double ToU = 1.0);
	/** Faixa que escurece de cima para baixo. */
	void Shade(double Top, double Bottom, const FLinearColor& Color);
	/** Moldura de metal de uma barra: as pontas inteiras e o meio esticado. */
	void Metal(FVector2D At, double Width, float Alpha = 1.0f);
	FSlateFontInfo MakeFont(EFont Font, double Size) const;
	/** Largura da tela nas mesmas medidas. */
	double GetWide() const;

	/** Letras lidas dos arquivos .ttf, na ordem de `EFont`. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UFont>> Fonts;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Bar;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Rule;
	/** A praça, atrás da tela de carregamento. */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Plaza;

	/** Pixels por unidade. */
	double Scale = 1.0;
	/** Parte da vida que acabou de sair, e o susto do golpe. */
	double Chip = 1.0;
	double Shaken = 0.0;
	double LastHp = 0.0;
	double Punch = 0.0;
	int32 Hits = 0;
	double HitsAlpha = 0.0;
	double FallenTime = 0.0;
	int32 Tip = 0;
	/** Quadros do último meio segundo. */
	double FpsTime = 0.0;
	int32 FpsFrames = 0;
	double Fps = 0.0;
	double Slowest = 0.0;
	double SlowestShown = 0.0;
};
