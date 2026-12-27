#pragma once

#include "Fx/MindRibbon.h"
#include "MindBladeTrail.generated.h"

/**
 * Rastro da lâmina: fita gerada das posições reais do fio durante o golpe (scripts/fx/blade_trail.gd).
 * Num quadro a espada varre dezenas de graus. Entre as amostras a curva é uma Catmull-Rom no tempo,
 * então o arco sai liso, sem quinas, mesmo com poucos quadros por golpe.
 */
UCLASS()
class PROJETOMINDUE_API UMindBladeTrail : public UMindRibbon
{
	GENERATED_BODY()

public:
	UMindBladeTrail();

	virtual void OnRegister() override;

	/** Rastro de um golpe do herói. `From` e `To`: trecho da lâmina, a partir do punho; `Windup`: segundos até acertar. */
	void Begin(const FLinearColor& Tint, double Width, double From, double To, double Windup);
	/** Começa agora e só para com `Close`. */
	void Open(const FLinearColor& Tint, double Width);
	void Close() { EmitUntil = FMath::Min(EmitUntil, Clock); }
	void Wipe();

	/** `Blade` sobe em +Z a partir do punho; `Center` é o tronco de quem golpeia, o centro do arco. */
	void Sample(const FTransform& Blade, const FVector& Center, bool bActive, double Delta);
	void SampleLine(const FVector& Base, const FVector& Tip, const FVector& Center, bool bActive, double Delta);

	/** Quantas amostras a fita tem agora. */
	int32 GetSampleCount() const { return Samples.Num(); }
	/** Vértices da ponta da lâmina, ao longo do arco, com os pontos interpolados. */
	TArray<FVector> GetEdge() const { return Edge; }

private:
	struct FSample
	{
		FVector Tip;
		FVector Base;
		FVector Center;
		double Time;
	};

	void Rebuild();

	TArray<FSample> Samples;
	TArray<FVector> Edge;
	FLinearColor Color = FLinearColor::White;
	double WidthScale = 1.0;
	double BladeFrom = 30.0;
	double BladeTo = 180.0;
	double Clock = 0.0;
	double EmitFrom = 0.0;
	double EmitUntil = 0.0;
};
