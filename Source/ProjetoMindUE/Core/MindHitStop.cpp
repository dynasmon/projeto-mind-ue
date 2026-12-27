#include "Core/MindHitStop.h"

#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"

double UMindHitStop::GetRealDelta(const UWorld& World)
{
	return FMath::Min(World.DeltaRealTimeSeconds, 0.05f);
}

void UMindHitStop::Stop(double Seconds)
{
	const UMindRules& Rules = MindData::Rules();
	if (Seconds > 0.0 && bEnabled && Rules.Settings.Defaults.bGameHitstop)
	{
		Left = FMath::Max(Left, FMath::Min(Seconds, static_cast<double>(Rules.Style.StopMax)));
		Apply(GetRealDelta(*GetWorld()));
	}
}

void UMindHitStop::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Left > 0.0)
	{
		const double Real = GetRealDelta(*GetWorld());
		Left = FMath::Max(0.0, Left - Real);
		Apply(Real);
	}
}

/** Velocidade do próximo quadro, supondo que ele dure o mesmo que este: a parte que passa do prazo já corre normal. */
void UMindHitStop::Apply(double FrameTime)
{
	const double Stopped = FrameTime > 0.0 ? FMath::Min(Left / FrameTime, 1.0) : (Left > 0.0 ? 1.0 : 0.0);
	GetWorld()->GetWorldSettings()->SetTimeDilation(FMath::Lerp(1.0, static_cast<double>(MindData::Rules().Style.StopScale), Stopped));
}

TStatId UMindHitStop::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindHitStop, STATGROUP_Tickables);
}
