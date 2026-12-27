#pragma once

#include "CoreMinimal.h"
#include "Data/MindTypes.h"

class AMindEnemy;
class AMindHero;
class APlayerController;
class FMindPainter;
class UMindTarget;

/** A câmera deste quadro, para levar pontos do mundo às medidas da interface. */
class FMindLens
{
public:
	FMindLens(const APlayerController& Player, double Pixels);
	/** Falso atrás da câmera. */
	bool Project(const FVector& Point, FVector2D& At) const;
	const FVector& GetEye() const { return Eye; }

private:
	FMatrix Matrix = FMatrix::Identity;
	FIntRect Area;
	FVector Eye = FVector::ZeroVector;
	double Pixels = 1.0;
	bool bValid = false;
};

/**
 * O que a interface desenha sobre o mundo: nome e vida dos inimigos, adagas de quem ataca fora da vista, números de dano
 * e de onde vieram os golpes (scripts/ui/world_overlay.gd).
 */
class FMindOverlay : public TSharedFromThis<FMindOverlay>
{
public:
	explicit FMindOverlay(AMindHero& InHero) : Hero(InHero) {}
	void Listen();

	void Advance(double Delta);
	void Draw(FMindPainter& Painter, const FMindLens& Lens) const;

	int32 CountNumbers() const { return Numbers.Num(); }

private:
	struct FNumber
	{
		FVector At;
		FVector2D Drift = FVector2D::ZeroVector;
		FVector2D Speed;
		double Age = 0.0;
		FString Text;
		EMindHitKind Kind;
	};
	/** Nome e barra de um alvo. */
	struct FPlate
	{
		/** Vida que a barra ainda mostra, de 0 a 1. */
		double Chip = 1.0;
		/** Segundos até a barra sumir. */
		double Hold = 0.0;
		double Bar = 0.0;
		double Hit = 0.0;
		double Name = 0.0;
		/** Há quanto tempo está em campo. */
		double Seen = 0.0;
	};
	struct FWound
	{
		FVector From;
		double Age = 0.0;
	};

	void DrawThreats(FMindPainter& Painter, const FMindLens& Lens) const;
	void DrawBar(FMindPainter& Painter, const FMindLens& Lens, const UMindTarget& Target, const FPlate& Plate) const;
	void DrawName(FMindPainter& Painter, const FMindLens& Lens, const AMindEnemy& Enemy, const FPlate& Plate) const;
	void DrawNumbers(FMindPainter& Painter, const FMindLens& Lens) const;

	AMindHero& Hero;
	TArray<FNumber> Numbers;
	TMap<TWeakObjectPtr<UMindTarget>, FPlate> Plates;
	TArray<FWound> Wounds;
};
