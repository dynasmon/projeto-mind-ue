#include "Animation/MindStrands.h"

#include "Core/MindMath.h"

namespace
{
	constexpr double MaxStep = 1.0 / 120.0;
	/** Um salto maior que este entre dois quadros é teletransporte, não movimento. */
	constexpr double Teleport = 200.0;
}

void FMindStrands::Clear()
{
	Strands.Empty();
	Capsules.Empty();
}

void FMindStrands::Add(const FBoneContainer& Bones, TConstArrayView<FCompactPoseBoneIndex> Chain)
{
	FStrand& Strand = Strands.AddDefaulted_GetRef();
	Strand.Bones = Chain;
	for (int32 Index = 0; Index < Chain.Num(); ++Index)
	{
		const FTransform Rest = FMindPose::GetRest(Bones, Chain[Index]);
		const bool bLast = Index == Chain.Num() - 1;
		// a ponta segue a direção do último elo
		const FVector From = bLast && Index > 0 ? FMindPose::GetRest(Bones, Chain[Index - 1]).GetTranslation() : Rest.GetTranslation();
		const FVector To = bLast ? Rest.GetTranslation() : FMindPose::GetRest(Bones, Chain[Index + 1]).GetTranslation();
		Strand.Axes.Add(Rest.GetRotation().UnrotateVector(To - From).GetSafeNormal());
		Strand.Lengths.Add(bLast ? Settings.TipLength : FVector::Dist(From, To));
	}
	Strand.Points.SetNumZeroed(Chain.Num());
	Strand.Speeds.SetNumZeroed(Chain.Num());
	Strand.RestPoints.SetNumZeroed(Chain.Num());
}

void FMindStrands::Reset(FStrand& Strand, const FTransform& Root, TConstArrayView<FQuat> Local, double Scale) const
{
	FVector Joint = Root.GetTranslation();
	FQuat Rotation = Root.GetRotation();
	for (int32 Index = 0; Index < Strand.Bones.Num(); ++Index)
	{
		Rotation = Index > 0 ? Rotation * Local[Index] : Rotation;
		Joint += Rotation.RotateVector(Strand.Axes[Index]) * Strand.Lengths[Index] * Scale;
		Strand.Points[Index] = Strand.RestPoints[Index] = Joint;
		Strand.Speeds[Index] = FVector::ZeroVector;
	}
	Strand.Root = Root;
	Strand.bAwake = true;
}

void FMindStrands::Step(FStrand& Strand, const FTransform& Root, TConstArrayView<FQuat> Local, TConstArrayView<FWorldCapsule> Body, const FVector& Wind, double Scale, double Delta) const
{
	const int32 Count = Strand.Bones.Num();
	FVector Joint = Root.GetTranslation();
	FQuat Rotation = Root.GetRotation();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Rotation = Index > 0 ? Rotation * Local[Index] : Rotation;
		const FVector RestDirection = Rotation.RotateVector(Strand.Axes[Index]);
		const double Length = Strand.Lengths[Index] * Scale;
		const FVector Rest = Joint + RestDirection * Length;
		const FVector RestSpeed = (Rest - Strand.RestPoints[Index]) / Delta;
		Strand.RestPoints[Index] = Rest;

		FVector& Point = Strand.Points[Index];
		FVector& Speed = Strand.Speeds[Index];
		const FVector Old = Point;
		const double Stiffness = FMath::Lerp(Settings.RootStiffness, Settings.TipStiffness, Count > 1 ? static_cast<double>(Index) / (Count - 1) : 0.0);
		const FVector Force = (Rest - Point) * Stiffness + RestSpeed * Settings.Damping + Wind * Settings.AirDrag - FVector(0.0, 0.0, Settings.Gravity);
		Speed = (Speed + Force * Delta) / (1.0 + (Settings.Damping + Settings.AirDrag) * Delta);
		Point += Speed * Delta;

		const auto KeepLength = [&] { Point = Joint + (Point - Joint).GetSafeNormal(UE_SMALL_NUMBER, RestDirection) * Length; };
		KeepLength();
		for (const FWorldCapsule& Capsule : Body)
		{
			const FVector Axis = FMath::ClosestPointOnSegment(Point, Capsule.A, Capsule.B);
			const FVector Out = Point - Axis;
			const double Gap = Capsule.Radius + Settings.Radius * Scale;
			if (Out.SizeSquared() < FMath::Square(Gap))
			{
				Point = Axis + Out.GetSafeNormal(UE_SMALL_NUMBER, RestDirection) * Gap;
				KeepLength();
			}
		}
		Speed = (Point - Old) / Delta;
		Rotation = MindMath::Swing(RestDirection, Point - Joint) * Rotation;
		Joint = Point;
	}
}

void FMindStrands::Simulate(FMindPose& Pose, const FTransform& ToWorld, const FVector& Wind, double Delta)
{
	const double Scale = ToWorld.GetScale3D().X;
	TArray<FWorldCapsule, TInlineAllocator<8>> Body;
	for (const FMindBoneCapsule& Capsule : Capsules)
	{
		const FTransform Bone = Pose.Get(Capsule.Bone) * ToWorld;
		const FVector Half(0.0, 0.0, Capsule.HalfLength);
		Body.Add({ Bone.TransformPosition(Capsule.Center - Half), Bone.TransformPosition(Capsule.Center + Half), Capsule.Radius * Scale });
	}

	const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Delta / MaxStep), 1, 8);
	for (FStrand& Strand : Strands)
	{
		// a pose animada de cada osso em relação ao anterior é a forma de repouso
		TArray<FQuat, TInlineAllocator<4>> Local;
		FTransform Above = Pose.Get(Strand.Bones[0]);
		const FTransform Root = Above * ToWorld;
		Local.Add(FQuat::Identity);
		for (int32 Index = 1; Index < Strand.Bones.Num(); ++Index)
		{
			const FTransform Bone = Pose.Get(Strand.Bones[Index]);
			Local.Add(Above.GetRotation().Inverse() * Bone.GetRotation());
			Above = Bone;
		}

		if (!Strand.bAwake || FVector::DistSquared(Strand.Root.GetTranslation(), Root.GetTranslation()) > FMath::Square(Teleport))
		{
			Reset(Strand, Root, Local, Scale);
		}
		else if (Delta > UE_SMALL_NUMBER)
		{
			const FTransform Start = Strand.Root;
			for (int32 Index = 1; Index <= Steps; ++Index)
			{
				FTransform Between;
				Between.Blend(Start, Root, static_cast<float>(Index) / Steps);
				Step(Strand, Between, Local, Body, Wind, Scale, Delta / Steps);
			}
			Strand.Root = Root;
		}

		FVector Joint = Root.GetTranslation();
		for (int32 Index = 0; Index < Strand.Bones.Num(); ++Index)
		{
			const FQuat Rotation = Pose.Get(Strand.Bones[Index]).GetRotation();
			const FVector Now = Rotation.RotateVector(Strand.Axes[Index]);
			Pose.Rotate(Strand.Bones[Index], MindMath::Swing(Now, ToWorld.InverseTransformVectorNoScale(Strand.Points[Index] - Joint)));
			Joint = Strand.Points[Index];
		}
	}
}
