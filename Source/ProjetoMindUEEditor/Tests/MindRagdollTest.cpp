#include "AnimationRuntime.h"
#include "Data/MindUnits.h"
#include "Engine/SkeletalMesh.h"
#include "Import/MindAssets.h"
#include "Import/MindJson.h"
#include "MeshDescription.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	/** Uma malha de inimigo na pose de descanso e o corpo físico dela. */
	struct FRagdoll
	{
		explicit FRagdoll(const FString& Model)
		{
			const FString Folder = TEXT("/Game/Mind/Characters/") + FString(Model.StartsWith(TEXT("ork")) ? TEXT("Ork") : TEXT("Goblin")) + TEXT("/Meshes/");
			Mesh = MindAssets::Find<USkeletalMesh>(Folder + TEXT("SK_") + Model);
			Asset = MindAssets::Find<UPhysicsAsset>(Folder + TEXT("PHYS_") + Model);
			if (Mesh)
			{
				FAnimationRuntime::FillUpComponentSpaceTransforms(Mesh->GetRefSkeleton(), Mesh->GetRefSkeleton().GetRefBonePose(), Rest);
			}
		}

		const FTransform& Of(FName Bone) const { return Rest[Mesh->GetRefSkeleton().FindBoneIndex(Bone)]; }

		/** Quanto a junta está dobrada, em graus, com o osso girado assim na malha: para a frente, para o lado e torcida. */
		FVector Bend(const FConstraintInstance& Joint, const FQuat& Turn = FQuat::Identity) const
		{
			const FQuat Child = Turn * Of(Joint.ConstraintBone1).GetRotation() * Joint.GetRefFrame(EConstraintFrame::Frame1).GetRotation();
			const FQuat Parent = Of(Joint.ConstraintBone2).GetRotation() * Joint.GetRefFrame(EConstraintFrame::Frame2).GetRotation();
			FQuat Swing, Twist;
			(Parent.Inverse() * Child).ToSwingTwist(FVector::XAxisVector, Swing, Twist);
			const auto Angle = [](double Part, double W) { return FMath::RadiansToDegrees(FMath::UnwindRadians(2.0 * FMath::Atan2(Part, W))); };
			return FVector(Angle(Swing.Z, Swing.W), Angle(Swing.Y, Swing.W), Angle(Twist.X, Twist.W));
		}

		bool Allows(const FConstraintInstance& Joint, const FQuat& Turn = FQuat::Identity) const
		{
			const FVector Now = Bend(Joint, Turn);
			return FMath::Abs(Now.X) <= Joint.GetAngularSwing1Limit() + 0.5 && FMath::Abs(Now.Y) <= Joint.GetAngularSwing2Limit() + 0.5 && FMath::Abs(Now.Z) <= Joint.GetAngularTwistLimit() + 0.5;
		}

		const USkeletalMesh* Mesh = nullptr;
		const UPhysicsAsset* Asset = nullptr;
		TArray<FTransform> Rest;
	};
}

/** O corpo físico de cada inimigo: as partes todas, cada junta no lugar do osso, a pose de descanso ao alcance dela, e joelho e cotovelo que só dobram para o lado certo. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindRagdollAssetTest, "ProjetoMind.Personagens.Corpos", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FMindRagdollAssetTest::RunTest(const FString&)
{
	int32 Values = 0;
	const TSharedPtr<FJsonObject> Enemies = FMindJson::Load(TEXT("inimigos.json"));
	TestEqual(TEXT("classes de inimigos"), Enemies->Values.Num(), 6);
	for (const auto& Entry : Enemies->Values)
	{
		const FString Model = Entry.Value->AsObject()->GetStringField(TEXT("model"));
		const auto Check = [&](bool bValue, const FString& What)
		{
			++Values;
			if (!bValue)
			{
				AddError(Model + TEXT(": ") + What);
			}
		};
		const FRagdoll Body(Model);
		Check(Body.Mesh && Body.Asset && Body.Mesh->GetPhysicsAsset() == Body.Asset, TEXT("a malha não usa o corpo físico dela"));
		if (!Body.Mesh || !Body.Asset)
		{
			continue;
		}

		TArray<FName> Expected = { TEXT("pelvis"), TEXT("spine_02"), TEXT("spine_03"), TEXT("head"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r") };
		const int32 Joints = Expected.Num() - 1;
		for (const TCHAR* Side : { TEXT("r"), TEXT("l") })
		{
			const TArray<TSharedPtr<FJsonValue>>* Tip = nullptr;
			if (Entry.Value->AsObject()->TryGetArrayField(FString(TEXT("tip_")) + Side, Tip) && FVector((*Tip)[0]->AsNumber(), (*Tip)[1]->AsNumber(), (*Tip)[2]->AsNumber()).Size() > 0.1)
			{
				Expected.Add(*(FString(TEXT("weapon_")) + Side));
			}
		}
		for (const FName Bone : Expected)
		{
			Check(Body.Asset->FindBodyIndex(Bone) != INDEX_NONE, TEXT("falta a parte ") + Bone.ToString());
		}
		Check(Body.Asset->SkeletalBodySetups.Num() == Expected.Num(), FString::Printf(TEXT("tem %d partes"), Body.Asset->SkeletalBodySetups.Num()));
		Check(Body.Asset->ConstraintSetup.Num() == Joints, FString::Printf(TEXT("tem %d juntas"), Body.Asset->ConstraintSetup.Num()));

		FString Sizes;
		double Lowest = DBL_MAX;
		for (const USkeletalBodySetup* Part : Body.Asset->SkeletalBodySetups)
		{
			const FTransform& Bone = Body.Of(Part->BoneName);
			Sizes += FString::Printf(TEXT(" %s"), *Part->BoneName.ToString());
			for (const FKSphylElem& Capsule : Part->AggGeom.SphylElems)
			{
				if (Capsule.GetCollisionEnabled() == ECollisionEnabled::NoCollision)
				{
					// chifres, orelhas e capa
					continue;
				}
				const FTransform At = Capsule.GetTransform() * Bone;
				const double Low = At.GetLocation().Z - FMath::Abs(At.GetUnitAxis(EAxis::Z).Z) * Capsule.Length / 2.0 - Capsule.Radius;
				if (!Part->BoneName.ToString().StartsWith(TEXT("weapon")))
				{
					Lowest = FMath::Min(Lowest, Low);
				}
				Sizes += FString::Printf(TEXT(" %.1fx%.1f"), Capsule.Radius, Capsule.Length + 2.0 * Capsule.Radius);
				Check(Capsule.Radius >= 1.5f && Capsule.Radius < 45.0f, TEXT("cápsula de tamanho estranho em ") + Part->BoneName.ToString());
			}
			Check(Part->AggGeom.GetElementCount() == Part->AggGeom.SphylElems.Num() && Part->AggGeom.SphylElems.Num() > 0, TEXT("forma que não é cápsula em ") + Part->BoneName.ToString());
			// os dois lados do corpo têm o mesmo porte
			const FString Name = Part->BoneName.ToString();
			const int32 Twin = Name.EndsWith(TEXT("_l")) && !Name.StartsWith(TEXT("weapon")) ? Body.Asset->FindBodyIndex(*(Name.LeftChop(1) + TEXT("r"))) : INDEX_NONE;
			if (Twin != INDEX_NONE)
			{
				const float Other = Body.Asset->SkeletalBodySetups[Twin]->AggGeom.SphylElems[0].Radius;
				Check(FMath::Abs(Part->AggGeom.SphylElems[0].Radius / Other - 1.0f) < 0.35f, FString::Printf(TEXT("%s tem raio %.1f de um lado e %.1f do outro"), *Name, Part->AggGeom.SphylElems[0].Radius, Other));
			}
		}
		// deitado ou de pé, o corpo encosta no chão onde a malha encosta
		const double Sole = Body.Mesh->GetMeshDescription(0)->ComputeBoundingBox().Min.Z;
		Check(FMath::Abs(Lowest - Sole) < 4.0, FString::Printf(TEXT("a sola fica em %.1f e a cápsula mais baixa em %.1f"), Sole, Lowest));
		AddInfo(FString::Printf(TEXT("%s: valores%s; sola %.1f, cápsula mais baixa %.1f"), *Model, *Sizes, Sole, Lowest));

		for (const UPhysicsConstraintTemplate* Template : Body.Asset->ConstraintSetup)
		{
			const FConstraintInstance& Joint = Template->DefaultInstance;
			const FString Name = Joint.ConstraintBone1.ToString();
			const FVector At = Body.Of(Joint.ConstraintBone1).TransformPosition(Joint.GetRefFrame(EConstraintFrame::Frame1).GetLocation());
			const FVector Above = Body.Of(Joint.ConstraintBone2).TransformPosition(Joint.GetRefFrame(EConstraintFrame::Frame2).GetLocation());
			Check(At.Equals(Body.Of(Joint.ConstraintBone1).GetLocation(), 0.05) && At.Equals(Above, 0.05), TEXT("a junta não está no osso: ") + Name);
			Check(Body.Allows(Joint), FString::Printf(TEXT("a pose de descanso está fora do alcance de %s: %s"), *Name, *Body.Bend(Joint).ToString()));
			// de lado: quem vê a esquerda tem +X; girar em volta de -X leva a perna para trás
			if (Name.StartsWith(TEXT("calf")))
			{
				const auto Turned = [&](double Degrees) { return Body.Allows(Joint, FQuat(-FVector::XAxisVector, FMath::DegreesToRadians(Degrees))); };
				Check(Turned(90.0) && !Turned(-40.0), TEXT("o joelho tem de dobrar para trás, e só para trás: ") + Name);
			}
			if (Name.StartsWith(TEXT("lowerarm")))
			{
				// com o braço caído ao lado do corpo, dobrar o cotovelo leva a mão para a frente
				const FVector Before = (Body.Of(Joint.ConstraintBone1).GetLocation() - Body.Of(Joint.ConstraintBone2).GetLocation()).GetSafeNormal();
				const FVector After = (Body.Of(*Name.Replace(TEXT("lowerarm"), TEXT("hand"))).GetLocation() - Body.Of(Joint.ConstraintBone1).GetLocation()).GetSafeNormal();
				const FVector Hinge = FVector::CrossProduct(Before, After).GetSafeNormal();
				Check(FQuat(Hinge, UE_HALF_PI).RotateVector(Before).Y > 0.5, TEXT("a mão tem de vir para a frente quando o cotovelo dobra: ") + Name);
				const auto Turned = [&](double Degrees) { return Body.Allows(Joint, FQuat(Hinge, FMath::DegreesToRadians(Degrees))); };
				Check(Turned(60.0) && !Turned(-80.0), TEXT("o cotovelo tem de dobrar para a frente, e só para a frente: ") + Name);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d valores conferidos"), Values));
	return true;
}

#endif
