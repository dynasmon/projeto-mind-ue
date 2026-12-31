#include "Player/MindHeroRig.h"

#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"

namespace
{
	constexpr double MaxGazeYaw = 60.0;
	constexpr double MaxGazePitch = 28.0;
	/** A cabeça e o pescoço dividem o olhar. */
	constexpr double GazeShare = 0.5;
	/** O antepé abaixo desta altura está no chão. */
	constexpr double ContactHeight = 5.5;
	constexpr int32 GripTurns = 8;
	/** Braço quase esticado, um pouco para dentro; o coice o recolhe e levanta o cano. */
	constexpr double AimReach = 0.94;
	constexpr double AimInward = 5.0;
	constexpr double KickBack = 10.0;
	constexpr double KickUp = 6.0;
	constexpr double KickTurn = 0.38;
	/** Parte da inclinação da mira que cabe ao tronco. */
	constexpr double AimLean = 0.45;
	constexpr int32 HairStrands = 7;
	/** Giro a mais do tronco e do pulso, em radianos por rad/s, e até onde vão. */
	constexpr double ChestGain = 0.034;
	constexpr double ChestLimit = 0.24;
	constexpr double WristGain = 0.020;
	constexpr double WristLimit = 0.30;
	/** Molas dos trancos: o quadril afunda e volta em um quarto de segundo; o tronco é o mesmo das criaturas. */
	constexpr double HipStiffness = 190.0;
	constexpr double HipDamping = 17.0;
	constexpr double ChestStiffness = 150.0;
	constexpr double ChestDamping = 13.0;
	constexpr double MaxHipSway = 16.0;
	constexpr double MaxChestSpeed = 9.0;
	/** As pernas já cedem inteiras com este tanto de `FootWeight`: num pouso o tranco vem antes de os pés assentarem no relevo. */
	constexpr double SwayFoot = 0.3;
	const double SpineShares[] = { 0.2, 0.3, 0.5 };
}

FMindHeroRig::FLimb FMindHeroRig::FindLimb(const FBoneContainer& Bones, FName Root, FName Middle, FName End)
{
	FLimb Limb;
	Limb.Root = FMindPose::Find(Bones, Root);
	Limb.Middle = FMindPose::Find(Bones, Middle);
	Limb.End = FMindPose::Find(Bones, End);
	const FVector Joint = FMindPose::GetRest(Bones, Limb.Middle).GetTranslation();
	Limb.RootLength = FVector::Dist(FMindPose::GetRest(Bones, Limb.Root).GetTranslation(), Joint);
	Limb.MiddleLength = FVector::Dist(Joint, FMindPose::GetRest(Bones, Limb.End).GetTranslation());
	return Limb;
}

void FMindHeroRig::FindBones(const FBoneContainer& Bones)
{
	Arms[0] = FindLimb(Bones, TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"));
	Arms[1] = FindLimb(Bones, TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"));
	Spine[0] = FMindPose::Find(Bones, TEXT("spine_01"));
	Spine[1] = FMindPose::Find(Bones, TEXT("spine_02"));
	Spine[2] = FMindPose::Find(Bones, TEXT("spine_03"));
	Legs[0] = FindLimb(Bones, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"));
	Legs[1] = FindLimb(Bones, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"));
	Balls[0] = FMindPose::Find(Bones, TEXT("ball_l"));
	Balls[1] = FMindPose::Find(Bones, TEXT("ball_r"));
	Pelvis = FMindPose::Find(Bones, TEXT("pelvis"));
	Neck = FMindPose::Find(Bones, TEXT("neck_01"));
	Head = FMindPose::Find(Bones, TEXT("head"));
	Sword = FMindPose::Find(Bones, TEXT("weapon_r"));
	SocketInHand[0] = FMindPose::GetRest(Bones, FMindPose::Find(Bones, TEXT("weapon_l"))).GetRelativeTransform(FMindPose::GetRest(Bones, Arms[0].End));
	SocketInHand[1] = FMindPose::GetRest(Bones, Sword).GetRelativeTransform(FMindPose::GetRest(Bones, Arms[1].End));

	Hair.Clear();
	for (int32 Index = 0; Index < HairStrands; ++Index)
	{
		FBone Chain[3] = { FBone(INDEX_NONE), FBone(INDEX_NONE), FBone(INDEX_NONE) };
		for (int32 Link = 0; Link < 3; ++Link)
		{
			Chain[Link] = FMindPose::Find(Bones, *FString::Printf(TEXT("hair_%d_%d"), Index, Link));
		}
		Hair.Add(Bones, Chain);
	}
	// os ossos do cabelo correm uns 5 cm à frente da superfície dos fios: a colisão fica por dentro da camisa
	Hair.Capsules = {
		{ Neck, FVector(0.0, 0.0, 3.0), 6.6, 5.4 },
		{ Spine[2], FVector(0.0, 3.6, 10.0), 9.5, 9.5 },
		{ Head, FVector(0.0, 1.0, 7.0), 9.5, 1.5 },
	};
}

void FMindHeroRig::Apply(FCompactPose& InPose, const FTransform& ToWorld, const FMindRigInput& Input, double Delta, FMindRigOutput& Output)
{
	FMindPose Pose(InPose);
	Carry(Pose, Input, Delta);
	Look(Pose, Input, Delta);
	Torso(Pose, Input);
	Aim(Pose, Input, 0);
	Aim(Pose, Input, 1);
	Guard(Pose, Input);
	if (!Wrist.IsIdentity(1e-4))
	{
		Pose.Rotate(Arms[1].End, Wrist);
	}
	Grip(Pose, Input, Delta);
	Feet(Pose, Input, Delta, Output);
	Hair.Simulate(Pose, ToWorld, Input.Wind, Delta);
}

void FMindHeroRig::Carry(FMindPose& Pose, const FMindRigInput& Input, double Delta)
{
	// mirando, a mão obedece à mira e não ao corpo
	const double Loose = 1.0 - FMath::Max(Input.AimWeight[0], Input.AimWeight[1]);
	const FQuat Turn = ChestCarry.Follow(Pose.Get(Spine[2]).GetRotation(), ChestGain * Input.Vigor * Loose, ChestLimit, Delta);
	Wrist = SwordCarry.Follow(Pose.Get(Sword).GetRotation(), WristGain * Input.WeaponMass * Loose, WristLimit * Input.WeaponMass, Delta);
	ChestSway.Speed = (ChestSway.Speed + Input.ChestKick).GetClampedToMaxSize(MaxChestSpeed);
	ChestSway.Advance(FVector::ZeroVector, ChestStiffness, ChestDamping, Delta);
	HipSway.Speed += Input.HipKick;
	HipSway.Advance(FVector::ZeroVector, HipStiffness, HipDamping, Delta);
	const FVector Extra = Turn.ToRotationVector() + ChestSway.At;
	if (Extra.SizeSquared() > 1e-8)
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Spine); ++Index)
		{
			Pose.Rotate(Spine[Index], FQuat::MakeFromRotationVector(Extra * SpineShares[Index]));
		}
	}
}

void FMindHeroRig::Look(FMindPose& Pose, const FMindRigInput& Input, double Delta)
{
	const FVector To = Input.LookPoint - Pose.GetPosition(Head);
	const double Side = FMath::RadiansToDegrees(FMath::Atan2(To.X, To.Y));
	const double Up = FMath::RadiansToDegrees(FMath::Atan2(To.Z, To.Size2D()));
	// alvo atrás: o pescoço volta ao meio em vez de forçar
	const double Reach = 1.0 - MindMath::SmoothStep(100.0, 145.0, FMath::Abs(Side));
	const FVector2D Want = FVector2D(FMath::Clamp(Side, -MaxGazeYaw, MaxGazeYaw) * Reach, FMath::Clamp(Up, -MaxGazePitch, MaxGazePitch)) * Input.LookWeight;
	Gaze = MindMath::Approach(Gaze, Want, 9.0, Delta);
	const FVector2D Share = FMath::DegreesToRadians(Gaze * GazeShare);
	const FQuat Turn = FQuat(FVector::ZAxisVector, -Share.X) * FQuat(FVector::XAxisVector, Share.Y);
	Pose.Rotate(Neck, Turn);
	Pose.Rotate(Head, Turn);
}

void FMindHeroRig::Torso(FMindPose& Pose, const FMindRigInput& Input)
{
	const double Raised = FMath::Max(Input.AimWeight[0], Input.AimWeight[1]);
	if (Raised <= 0.001 && Input.GuardWeight <= 0.001)
	{
		return;
	}
	const FVector To = Input.AimPoint - Pose.GetPosition(Spine[2]);
	const double Pitch = FMath::Clamp(FMath::Atan2(To.Z, To.Size2D()), -0.9, 0.9) * AimLean * Raised;
	const double Twist = Input.GuardTwist * MindMath::SmoothStep(0.0, 1.0, Input.GuardWeight);
	const FQuat Turn = FQuat(FVector::ZAxisVector, Twist / 3.0) * FQuat(FVector::XAxisVector, Pitch / 3.0);
	for (const FBone Bone : Spine)
	{
		Pose.Rotate(Bone, Turn);
	}
}

void FMindHeroRig::Reach(FMindPose& Pose, const FLimb& Arm, const FTransform& Goal, const FVector& Pole, double Weight, double PoleWeight)
{
	const FTransform Hand = Pose.Get(Arm.End);
	const FVector Elbow = (Pose.GetPosition(Arm.Middle) - Pose.GetPosition(Arm.Root)).GetSafeNormal();
	Pose.BendTo(Arm.Root, Arm.Middle, Arm.End, Arm.RootLength, Arm.MiddleLength, FMath::Lerp(Hand.GetTranslation(), Goal.GetTranslation(), Weight), FMath::Lerp(Elbow, Pole, PoleWeight));
	Pose.SetRotation(Arm.End, FQuat::Slerp(Hand.GetRotation(), Goal.GetRotation(), Weight));
}

void FMindHeroRig::Aim(FMindPose& Pose, const FMindRigInput& Input, int32 Side)
{
	const double Weight = MindMath::SmoothStep(0.0, 1.0, Input.AimWeight[Side]);
	if (Weight <= 0.001)
	{
		return;
	}
	const FLimb& Arm = Arms[Side];
	const double Outward = Side == 0 ? 1.0 : -1.0;
	const double Kick = Input.Recoil[Side];
	const FVector Shoulder = Pose.GetPosition(Arm.Root);
	const FVector Way = (Input.AimPoint - Shoulder).GetSafeNormal();
	const FVector Place = Shoulder + Way * ((Arm.RootLength + Arm.MiddleLength) * AimReach - KickBack * Kick) + FVector(-Outward * AimInward, 0.0, 2.0 + KickUp * Kick);
	const FVector Barrel = FQuat(FVector::XAxisVector, KickTurn * Kick).RotateVector((Input.AimPoint - Place).GetSafeNormal());
	// a mão é que chega a `Place`; o soquete só dá a direção do cano
	FTransform Goal = SocketInHand[Side].Inverse() * FTransform(FRotationMatrix::MakeFromXZ(Barrel, FVector(Outward * 0.10, 0.0, 1.0)).ToQuat());
	Goal.SetTranslation(Place);
	Reach(Pose, Arm, Goal, FVector(Outward * 0.75, -0.1, -0.65), Weight, Weight);
}

void FMindHeroRig::Guard(FMindPose& Pose, const FMindRigInput& Input)
{
	const double Weight = MindMath::SmoothStep(0.0, 1.0, Input.GuardWeight);
	if (Weight > 0.001)
	{
		Reach(Pose, Arms[1], SocketInHand[1].Inverse() * FTransform(Input.GuardSword, Pose.GetPosition(Spine[1]) + Input.GuardHand), FVector(-0.75, -0.25, -0.75), Weight, Weight);
	}
}

void FMindHeroRig::Grip(FMindPose& Pose, const FMindRigInput& Input, double Delta)
{
	const FLimb& LeftArm = Arms[0];
	if (Input.GripWeight <= 0.001 || Input.AimWeight[0] >= 0.5)
	{
		GripReach = 0.0;
		return;
	}
	const FTransform Handle = Pose.Get(Sword);
	const FVector Blade = Handle.GetUnitAxis(EAxis::Z);
	const FVector Shoulder = Pose.GetPosition(LeftArm.Root);
	const double Arm = LeftArm.RootLength + LeftArm.MiddleLength;
	const auto HandAt = [&](int32 Turn)
	{
		const FTransform Socket(FQuat(Blade, UE_DOUBLE_TWO_PI * Turn / GripTurns) * Handle.GetRotation(), Handle.GetTranslation() + Blade * Input.GripOffset);
		return SocketInHand[0].Inverse() * Socket;
	};
	const auto Score = [&](const FTransform& Hand)
	{
		const FVector Reach = Hand.GetTranslation() - Shoulder;
		return FVector::DotProduct(Hand.GetUnitAxis(EAxis::Z), Reach.GetSafeNormal()) - 0.06 * FMath::Max(0.0, Reach.Size() - Arm);
	};
	// o giro em torno do cabo que deixa a mão na linha do antebraço
	FTransform Best = HandAt(GripTurn);
	double BestScore = Score(Best) + 0.15;
	for (int32 Turn = 0; Turn < GripTurns; ++Turn)
	{
		const FTransform Hand = HandAt(Turn);
		if (const double Value = Score(Hand); Value > BestScore)
		{
			BestScore = Value;
			Best = Hand;
			GripTurn = Turn;
		}
	}

	// só segura se alcança sem atravessar o tronco; senão o braço segue o clipe
	FVector OnArm, OnBody;
	FMath::SegmentDistToSegmentSafe(Shoulder, Best.GetTranslation(), Pose.GetPosition(Pelvis), Pose.GetPosition(Neck), OnArm, OnBody);
	const double Can = (1.0 - MindMath::SmoothStep(Arm * 1.02, Arm * 1.28, FVector::Dist(Best.GetTranslation(), Shoulder))) * MindMath::SmoothStep(7.0, 14.0, FVector::Dist(OnArm, OnBody));
	GripReach = MindMath::Approach(GripReach, Can, 22.0, Delta);
	const double Weight = MindMath::SmoothStep(0.0, 1.0, Input.GripWeight) * GripReach;
	if (Weight < 0.002)
	{
		return;
	}
	Reach(Pose, LeftArm, Best, FVector(0.6, -0.1, -0.8), Weight, Weight * 0.6);
}

void FMindHeroRig::Feet(FMindPose& Pose, const FMindRigInput& Input, double Delta, FMindRigOutput& Output)
{
	const double FootHeight = MindData::Rules().Rig.FootHeight;
	FTransform Before[2];
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Before[Side] = Pose.Get(Legs[Side].End);
		Output.Foot[Side] = Before[Side].GetTranslation();
		const FVector Ball = Pose.GetPosition(Balls[Side]);
		const bool bDown = Ball.Z < ContactHeight;
		Output.Contact[Side] = bDown && !bFootDown[Side] ? TOptional<FVector>(Ball) : TOptional<FVector>();
		bFootDown[Side] = bDown;
		FootOffset[Side] = MindMath::Approach(FootOffset[Side], Input.Ground[Side], 16.0, Delta);
		FootNormal[Side] = MindMath::Approach(FootNormal[Side], Input.Slope[Side], 16.0, Delta).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	}
	const double Weight = Input.FootWeight;
	PelvisDrop = MindMath::Approach(PelvisDrop, FMath::Min3(FootOffset[0], FootOffset[1], 0.0) * Weight, 12.0, Delta);
	const FVector Sway = HipSway.At.GetClampedToMaxSize(MaxHipSway) * FMath::Min(Weight / SwayFoot, 1.0);
	if (FMath::Abs(PelvisDrop) < 0.2 && Sway.SizeSquared() < 0.01 && FMath::Max(FMath::Abs(FootOffset[0]), FMath::Abs(FootOffset[1])) * Weight < 0.4 && FMath::Min(FootNormal[0].Z, FootNormal[1].Z) > 0.999)
	{
		return;
	}

	FTransform Hips = Pose.Get(Pelvis);
	Hips.AddToTranslation(FVector(0.0, 0.0, PelvisDrop) + Sway);
	Pose.Set(Pelvis, Hips);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FLimb& Leg = Legs[Side];
		const FVector Foot = Before[Side].GetTranslation();
		const FVector Knee = (Pose.GetPosition(Leg.Middle) - Pose.GetPosition(Leg.Root)).GetSafeNormal();
		Pose.BendTo(Leg.Root, Leg.Middle, Leg.End, Leg.RootLength, Leg.MiddleLength, Foot + FVector(0.0, 0.0, FootOffset[Side] * Weight), Knee * 0.4 + FVector::YAxisVector);
		// a sola acompanha a inclinação só enquanto está perto do chão
		const double Planted = FMath::Clamp(1.0 - (Foot.Z - FootHeight) / 16.0, 0.0, 1.0) * Weight;
		Pose.SetRotation(Leg.End, FQuat::Slerp(FQuat::Identity, MindMath::Swing(FVector::UpVector, FootNormal[Side]), Planted) * Before[Side].GetRotation());
	}
}
