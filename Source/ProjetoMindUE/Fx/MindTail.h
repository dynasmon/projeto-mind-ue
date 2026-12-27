#pragma once

#include "Fx/MindRibbon.h"
#include "MindTail.generated.h"

/** Cauda de um projétil: fita de frente para a câmera pelos últimos lugares por onde ele passou (scripts/fx/ribbon.gd). */
UCLASS()
class PROJETOMINDUE_API UMindTail : public UMindRibbon
{
	GENERATED_BODY()

public:
	virtual void OnRegister() override;

	/** Cada ponto fica `InLife` segundos. */
	void Begin(const FLinearColor& InColor, double InHalfWidth, double InLife);
	void Push(const FVector& At, double Now);
	/** Refaz a fita para onde a câmera está agora. */
	void Face(const FVector& Camera, double Now);
	double GetLife() const { return Life; }

private:
	struct FPoint
	{
		FVector At;
		double Time;
	};
	TArray<FPoint> Points;
	FLinearColor Color = FLinearColor::White;
	double HalfWidth = 10.0;
	double Life = 0.25;
};
