#include "Fx/MindHand.h"

#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const TCHAR* const Fingers[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") };
	/** Dobra de cada falange, em radianos. A segunda linha é a do polegar, que dobra menos. */
	constexpr double OpenBend[2][3] = { { -0.42, 0.42, 0.30 }, { -0.35, 0.10, 0.10 } };
	constexpr double ShutBend[2][3] = { { 0.95, 1.35, 0.95 }, { 0.35, 0.50, 0.60 } };
	constexpr double Tremor = 0.05;
	constexpr double Giant = 13.0;
	/** Quanto a mão fica enterrada antes de subir, e o que nunca sai do chão. */
	constexpr double Buried = 440.0;
	constexpr double Sunk = 55.0;
	/** O antebraço vira fumaça antes do pulso, a esta parte do caminho. */
	constexpr double Frayed = 0.8;

	/** A posição de um ponto da malha como os materiais a leem: em metros e nos eixos da Godot. */
	FVector AsPainted(const FVector& At) { return FVector(At.X, At.Z, At.Y) / 100.0; }
}

void UMindHand::OnRegister()
{
	const UMindCatalog& Art = MindData::Catalog(TEXT("Fx"));
	SetSkinnedAssetAndUpdate(Art.Find<USkeletalMesh>(TEXT("mesh_hand")));
	Super::OnRegister();

	const FReferenceSkeleton& Skeleton = GetSkinnedAsset()->GetRefSkeleton();
	const TArray<FTransform>& Local = Skeleton.GetRefBonePose();
	TArray<FTransform> Rest = Local;
	for (int32 Bone = 1; Bone < Rest.Num(); ++Bone)
	{
		Rest[Bone] = Local[Bone] * Rest[Skeleton.GetParentIndex(Bone)];
	}
	const auto Find = [&](const TCHAR* Bone) { return Rest[Skeleton.FindBoneIndex(Bone)].GetLocation(); };
	const FVector Elbow = Find(TEXT("lowerarm_r"));
	const FVector Wrist = Find(TEXT("hand_r"));
	const FVector Rise = (Find(TEXT("middle_01_r")) - Elbow).GetSafeNormal();
	const FVector Across = FVector::VectorPlaneProject(Find(TEXT("index_01_r")) - Find(TEXT("pinky_01_r")), Rise).GetSafeNormal();
	Upright = FTransform(FRotationMatrix::MakeFromXZ(Across, Rise).ToQuat(), Elbow).Inverse();

	Joints.Reset();
	for (const TCHAR* Finger : Fingers)
	{
		const int32 Row = FCString::Strcmp(Finger, TEXT("thumb")) == 0;
		for (int32 Part = 0; Part < 3; ++Part)
		{
			const int32 Bone = Skeleton.FindBoneIndex(*FString::Printf(TEXT("%s_0%d_r"), Finger, Part + 1));
			Joints.Add({ Bone, Local[Bone].GetRotation(), Rest[Bone].GetRotation().UnrotateVector(Across), OpenBend[Row][Part], ShutBend[Row][Part], static_cast<double>(Part) });
		}
	}

	UMaterialInstanceDynamic* Skin = CreateDynamicMaterialInstance(0, Art.Find<UMaterialInterface>(TEXT("abyss")));
	const FVector Along = AsPainted(Wrist - Elbow);
	Skin->SetVectorParameterValue(TEXT("Root"), FLinearColor(FVector4(AsPainted(Elbow), Along.Size() * Frayed)));
	Skin->SetVectorParameterValue(TEXT("Along"), FLinearColor(Along.GetSafeNormal()));
}

void UMindHand::Pose(const FVector& At, double Yaw, double Rise, double Grip, double Time)
{
	for (const FJoint& Joint : Joints)
	{
		// o sentido do giro é o contrário do da Godot
		const double Bend = FMath::Lerp(Joint.Open, Joint.Shut, Grip) + Tremor * FMath::Sin(Time * 9.0 + Joint.Phase);
		BoneSpaceTransforms[Joint.Bone].SetRotation(Joint.Rest * FQuat(Joint.Hinge, -Bend));
	}
	MarkRefreshTransformDirty();
	const FQuat Turn = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Yaw + 90.0)) * FQuat(FVector::XAxisVector, 0.18 - 0.30 * Grip);
	SetWorldTransform(Upright * FTransform(Turn, At - FVector(0.0, 0.0, Buried * (1.0 - Rise) + Sunk), FVector(Giant)));
}
