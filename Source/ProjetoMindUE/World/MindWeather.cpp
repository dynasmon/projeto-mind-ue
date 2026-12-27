#include "World/MindWeather.h"

#include "Engine/World.h"

FVector UMindWeather::GetWind(const UWorld* World, const FVector& At)
{
	const FVector Direction(0.86, 0.5, 0.0);
	const double Time = World->GetTimeSeconds();
	const double Front = FVector::DotProduct(At, Direction) / 900.0;
	const double Gust = FMath::PerlinNoise1D(Time * 0.45 - Front) * 0.65 + FMath::PerlinNoise1D(Time * 1.7 - Front * 2.0 + 31.0) * 0.35;
	return Direction * (90.0 + 150.0 * FMath::Max(0.0, Gust));
}
