#include "Core/MindStage.h"

#include "Core/MindHitStop.h"
#include "Core/MindOptions.h"
#include "Engine/World.h"

void UMindStage::Punch(double Force, const FLinearColor& Color)
{
	Hit = FMath::Max(Hit, Force);
	HitColor = Color;
}

void UMindStage::Reset()
{
	EnemyTime = 1.0;
	Noir = Cine = Dusk = Hit = Speed = Shatter = 0.0;
}

FVector4 UMindStage::GetScreen() const
{
	const double Shown = MindOptions::Get().bGameScreenFx ? 1.0 : 0.0;
	return FVector4(Hit * Hit * Shown, Speed * Shown, Noir, Shatter * Shown);
}

void UMindStage::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// em tempo real: a pausa de impacto não segura a marca na tela
	const double Real = UMindHitStop::GetRealDelta(*GetWorld());
	Hit = FMath::Max(0.0, Hit - 4.5 * Real);
	Speed = FMath::Max(0.0, Speed - 3.6 * Real);
	Shatter = FMath::Max(0.0, Shatter - 1.35 * Real);
}

TStatId UMindStage::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindStage, STATGROUP_Tickables);
}
