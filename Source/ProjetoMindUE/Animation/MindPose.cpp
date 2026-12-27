#include "Animation/MindPose.h"

#include "Core/MindMath.h"

void FMindPose::BendTo(FBone Root, FBone Middle, FBone End, double RootLength, double MiddleLength, const FVector& Target, const FVector& Pole)
{
	const FVector Start = GetPosition(Root);
	const FVector Reach = Target - Start;
	const double Distance = FMath::Clamp(Reach.Size(), FMath::Abs(RootLength - MiddleLength) + 1.0, (RootLength + MiddleLength) * 0.999);
	const FVector Forward = Reach.GetSafeNormal();
	FVector Side = FVector::VectorPlaneProject(Pole, Forward);
	Side = Side.SizeSquared() > 1e-6 ? Side.GetSafeNormal() : FVector::CrossProduct(Forward, FVector::XAxisVector).GetSafeNormal();
	const double Cosine = FMath::Clamp((FMath::Square(RootLength) + FMath::Square(Distance) - FMath::Square(MiddleLength)) / (2.0 * RootLength * Distance), -1.0, 1.0);
	const FVector Joint = Start + (Forward * Cosine + Side * FMath::Sqrt(1.0 - Cosine * Cosine)) * RootLength;
	Rotate(Root, MindMath::Swing(GetPosition(Middle) - Start, Joint - Start));
	const FVector Bent = GetPosition(Middle);
	Rotate(Middle, MindMath::Swing(GetPosition(End) - Bent, Start + Forward * Distance - Bent));
}
