#include "Animation/MindWeight.h"

namespace
{
	constexpr double MaxStep = 1.0 / 120.0;
	/** Mais rápido que isto é troca de pose, não movimento. Em rad/s. */
	constexpr double MaxTurn = 26.0;
	constexpr double CarryStiffness = 420.0;
	constexpr double CarryDamping = 25.0;
	/** Parte da preparação que anda no passo do relógio; o resto fica para o fim. */
	constexpr double Steady = 0.5;
}

void FMindSpring::Advance(const FVector& Target, double Stiffness, double Damping, double Delta)
{
	const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Delta / MaxStep), 1, 12);
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		Speed += ((Target - At) * Stiffness - Speed * Damping) * Delta / Steps;
		At += Speed * Delta / Steps;
	}
}

FQuat FMindCarry::Follow(const FQuat& Now, double Gain, double Limit, double Delta)
{
	if (Delta > UE_SMALL_NUMBER)
	{
		FQuat Step = Now * Before.Inverse();
		Step.EnforceShortestArcWith(FQuat::Identity);
		const FVector Turn = bAwake ? (Step.ToRotationVector() / Delta).GetClampedToMaxSize(MaxTurn) : FVector::ZeroVector;
		Spring.Advance((Turn * Gain).GetClampedToMaxSize(Limit), CarryStiffness, CarryDamping, Delta);
		Before = Now;
		bAwake = true;
	}
	return FQuat::MakeFromRotationVector(Spring.At);
}

void FMindCarry::Stop()
{
	Spring.Stop();
	bAwake = false;
}

double MindWeight::Windup(double Elapsed)
{
	return Elapsed < 1.0 ? Elapsed * (Steady + (1.0 - Steady) * Elapsed * Elapsed) : Elapsed;
}
