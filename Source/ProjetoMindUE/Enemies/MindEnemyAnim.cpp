#include "Enemies/MindEnemyAnim.h"

#include "Animation/AnimSequence.h"
#include "Data/MindEnemyData.h"
#include "Enemies/MindEnemy.h"
#include "Enemies/MindRagdoll.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "World/MindWeather.h"

namespace
{
	/** Três tiras de quatro ossos, dos ombros à barra. */
	constexpr int32 CapeStrips = 3;
	constexpr int32 CapeLinks = 4;
	/** Em que a capa pousa; os de cima no esqueleto primeiro. */
	const FName HolderNames[] = { TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r") };
	/** Peso da capa nas costas de quem está de pé, em cm/s²; caída, ela tem o do corpo. */
	constexpr double CapeWeight = 980.0;

	/** Onde o osso do corpo solto vai estar no fim do quadro, na malha: a pose sai antes do passo da física e tem de servir para depois dele. */
	FTransform Foresee(const USkeletalMeshComponent& Mesh, FName Name, double Delta)
	{
		FTransform Bone = Mesh.GetBoneTransform(Name);
		const FBodyInstance* Part = Mesh.GetBodyInstance(Name);
		for (FName Above = Mesh.GetParentBone(Name); !Part && !Above.IsNone(); Above = Mesh.GetParentBone(Above))
		{
			Part = Mesh.GetBodyInstance(Above);
		}
		if (Part)
		{
			const FQuat Turn = FQuat::MakeFromRotationVector(Part->GetUnrealWorldAngularVelocityInRadians() * Delta);
			const FVector Center = Part->GetCOMPosition();
			FVector Step = Part->GetUnrealWorldVelocity() * Delta;
			// quem vai bater no chão neste quadro para nele, apoiado na sua grossura
			double Thick = DBL_MAX;
			for (const FKSphylElem& Shape : Part->GetBodySetup()->AggGeom.SphylElems)
			{
				if (Shape.GetCollisionEnabled() != ECollisionEnabled::NoCollision)
				{
					Thick = FMath::Min(Thick, Shape.Radius * Mesh.GetComponentScale().Z);
				}
			}
			Step.Z = FMath::Max(Step.Z, FMath::Min(0.0, FMindRagdoll::FindFloor(*Mesh.GetWorld(), Center, -UE_BIG_NUMBER) + Thick - Center.Z));
			Bone.SetTranslation(Center + Step + Turn.RotateVector(Bone.GetTranslation() - Center));
			Bone.SetRotation(Turn * Bone.GetRotation());
		}
		return Bone.GetRelativeTransform(Mesh.GetComponentTransform());
	}
}

void FMindEnemyAnimProxy::PreEvaluateAnimation(UAnimInstance* Instance)
{
	Super::PreEvaluateAnimation(Instance);
	UMindEnemyAnim& Owner = *CastChecked<UMindEnemyAnim>(Instance);
	Input = Owner.Flex;
	ToWorld = Owner.GetSkelMeshComponent()->GetComponentTransform();
	Wind = UMindWeather::GetWind(Owner.GetWorld(), ToWorld.GetTranslation());
	Fallen.Reset();
	Grounds.Reset();
	if (bCape && Owner.bLoose)
	{
		const double Frame = Owner.GetWorld()->GetDeltaSeconds();
		for (const FName Name : HolderNames)
		{
			Fallen.Add(Foresee(*Owner.GetSkelMeshComponent(), Name, Frame));
		}
		// rolando a escada a ponta muda de degrau num quadro só: vale o mais alto entre onde ela está e onde vai estar
		const TArray<FVector> Now = Cape.GetPoints();
		const TArray<FVector> Next = Cape.GetPoints(Frame);
		for (int32 Index = 0; Index < Now.Num(); ++Index)
		{
			const auto Under = [&](const FVector& Point) { return FMindRagdoll::FindFloor(*Owner.GetWorld(), FVector(Point.X, Point.Y, Now[Index].Z + 50.0), ToWorld.GetTranslation().Z); };
			Grounds.Add(FMath::Max(Under(Now[Index]), Under(Next[Index])));
		}
	}
	Owner.Flex.Kick = FVector::ZeroVector;
	Owner.Flex.bCalm = false;
}

void FMindEnemyAnimProxy::FindBones(const FBoneContainer& Bones)
{
	Flex.FindBones(Bones);
	Cape.Clear();
	CapeBones.Reset();
	Holders.Reset();
	bCape = FMindPose::Find(Bones, TEXT("capa_0_0")).IsValid();
	if (!bCape)
	{
		return;
	}
	// couro pesado: o peso manda na forma, como no original; demora a seguir o corpo e quase não liga para o vento
	Cape.Settings = { .RootStiffness = 22.0, .TipStiffness = 10.0, .Damping = 3.2, .AirDrag = 0.9, .Gravity = CapeWeight, .Radius = 4.0, .TipLength = 20.0, .Weave = 0.7, .Follow = 0.75, .Fold = 0.2 };
	for (int32 Strip = 0; Strip < CapeStrips; ++Strip)
	{
		TArray<FCompactPoseBoneIndex, TInlineAllocator<CapeLinks>> Chain;
		for (int32 Link = 0; Link < CapeLinks; ++Link)
		{
			Chain.Add(FMindPose::Find(Bones, *FString::Printf(TEXT("capa_%d_%d"), Strip, Link)));
		}
		Cape.Add(Bones, Chain);
		CapeBones.Append(Chain);
	}
	for (const FName Name : HolderNames)
	{
		Holders.Add(FMindPose::Find(Bones, Name));
	}
	const auto Bone = [&](const TCHAR* Name) { return FMindPose::Find(Bones, Name); };
	Cape.Capsules = {
		{ Bone(TEXT("thigh_l")), FVector(0.0, 0.0, 12.0), 13.0, 17.0 },
		{ Bone(TEXT("thigh_r")), FVector(0.0, 0.0, 12.0), 13.0, 17.0 },
	};
	Cape.Drape(Bones, { Bone(TEXT("pelvis")), Bone(TEXT("spine_01")), Bone(TEXT("spine_02")), Bone(TEXT("spine_03")), Bone(TEXT("neck_01")) });
}

void FMindEnemyAnimProxy::Adjust(FPoseContext& Output, double Elapsed)
{
	Flex.Apply(Output.Pose, Input, Elapsed);
	Cape.Settings.Gravity = Fallen.IsEmpty() ? CapeWeight : FMindRagdoll::Weight;
	if (bCape && Fallen.IsEmpty())
	{
		FMindPose Pose(Output.Pose);
		Cape.Simulate(Pose, ToWorld, Wind, Elapsed);
	}
	else if (bCape)
	{
		// a física não lê esta pose, só os ossos que ela não move: aqui entra a capa, em relação ao corpo como ele está
		FCompactPose Body;
		Body.CopyBonesFrom(Output.Pose);
		FMindPose Pose(Body);
		for (int32 Index = 0; Index < Holders.Num(); ++Index)
		{
			Pose.Set(Holders[Index], Fallen[Index]);
		}
		Cape.Simulate(Pose, ToWorld, Wind, Elapsed, Grounds);
		for (const FCompactPoseBoneIndex Bone : CapeBones)
		{
			Output.Pose[Bone] = Body[Bone];
		}
	}
}

FName UMindEnemyAnim::GetCatalogId() const
{
	return CastChecked<AMindEnemy>(GetOwningActor())->GetData().GetCatalogId();
}

void UMindEnemyAnim::Loop(FName Clip, double Blend, double Speed)
{
	if (Current != Clip)
	{
		Play(Clip, Blend);
		// cada um começa num ponto do passo: um grupo não marcha junto
		Clips.Seek(FMath::FRand() * FindClip(Clip).GetPlayLength());
	}
	Clips.Rate = Speed;
}

void UMindEnemyAnim::Once(FName Clip, double Blend, double Speed, double From, double To)
{
	Play(Clip, Blend, Speed, From, To);
}

void UMindEnemyAnim::Pose(FName Clip, double Time)
{
	if (Current != Clip)
	{
		Play(Clip, 0.12, 0.0, Time);
	}
	Clips.Seek(Time);
}
