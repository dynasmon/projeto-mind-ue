#include "Enemies/MindFlex.h"

#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"

namespace
{
	constexpr double Damping = 11.0;
	constexpr double MaxSpeed = 14.0;
	constexpr double MaxStep = 1.0 / 120.0;
}

void FMindFlex::FindBones(const FBoneContainer& Bones)
{
	Spine.Reset();
	for (const FMindBoneWeight& Bone : MindData::Rules().Flex.Bones)
	{
		Spine.Add(FMindPose::Find(Bones, Bone.Bone));
	}
}

void FMindFlex::Apply(FCompactPose& Pose, const FMindFlexInput& Input, double Delta)
{
	if (Input.bCalm)
	{
		Angle = Speed = FVector::ZeroVector;
		Look = FVector2D::ZeroVector;
		Lean = 0.0;
	}
	Speed = (Speed + Input.Kick).GetClampedToMaxSize(MaxSpeed);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Delta / MaxStep), 1, 12);
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		Speed += (-Angle * Input.Stiffness - Speed * Damping) * Delta / Steps;
		Angle += Speed * Delta / Steps;
	}
	Look = MindMath::Approach(Look, Input.Look, 7.0, Delta);
	Lean = MindMath::Approach(Lean, Input.Lean, 16.0, Delta);

	const FMindFlexRules& Rules = MindData::Rules().Flex;
	const auto Share = [](const TArray<float>& Shares, int32 Index) { return Shares.IsValidIndex(Index) ? Shares[Index] : 0.0f; };
	FMindPose Body(Pose);
	for (int32 Index = 0; Index < Spine.Num(); ++Index)
	{
		if (Spine[Index].IsValid())
		{
			const FQuat Twist = FQuat::MakeFromRotationVector(Angle * Rules.Bones[Index].Weight);
			const FQuat Rise(FVector::XAxisVector, Lean * Share(Rules.Lean, Index) + Look.Y * Share(Rules.Look, Index));
			const FQuat Turn(FVector::ZAxisVector, Look.X * Share(Rules.Look, Index));
			Body.Rotate(Spine[Index], Turn * Rise * Twist);
		}
	}
}
