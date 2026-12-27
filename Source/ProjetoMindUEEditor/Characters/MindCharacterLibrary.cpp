#include "Characters/MindCharacterLibrary.h"

#include "AnimationRuntime.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/PackageName.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "ProjetoMindUE.h"
#include "SkeletalMeshAttributes.h"

namespace
{
	/** Parte dos vértices de cada ponta que não conta: uma tira de couro solta não estica nem engorda a cápsula. */
	constexpr double SkipLength = 0.03;
	constexpr double SkipWidth = 0.08;
	constexpr double MinRadius = 1.5;
	/** Abaixo disto não há carne: é um osso de apoio. */
	constexpr int32 MinVertices = 12;
	/** Uma dobradiça também cede um pouco para os outros lados. */
	constexpr float HingeSlack = 4.0f;
	/** Freio do ar e das juntas, em 1/s: um corpo não balança como corda. */
	constexpr float LinearDamping = 0.05f;
	constexpr float AngularDamping = 1.2f;

	const FVector Lateral = FVector::XAxisVector;

	/** Malha na pose de descanso: onde cada osso está e os vértices que ele leva mais que os outros. */
	struct FFlesh
	{
		explicit FFlesh(const USkeletalMesh& Mesh) : Bones(Mesh.GetRefSkeleton())
		{
			FAnimationRuntime::FillUpComponentSpaceTransforms(Bones, Bones.GetRefBonePose(), Rest);
			Of.SetNum(Bones.GetNum());
			const FMeshDescription* Source = Mesh.GetMeshDescription(0);
			if (!Source)
			{
				return;
			}
			const FSkeletalMeshConstAttributes Attributes(*Source);
			const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
			const FSkinWeightsVertexAttributesConstRef Weights = Attributes.GetVertexSkinWeights();
			for (const FVertexID Vertex : Source->Vertices().GetElementIDs())
			{
				int32 Bone = INDEX_NONE;
				float Most = 0.0f;
				for (const UE::AnimationCore::FBoneWeight Weight : Weights.Get(Vertex))
				{
					if (Weight.GetWeight() > Most)
					{
						Most = Weight.GetWeight();
						Bone = Weight.GetBoneIndex();
					}
				}
				if (Of.IsValidIndex(Bone))
				{
					Of[Bone].Add(FVector(Positions[Vertex]));
				}
			}
		}

		FVector At(FName Bone) const { return Rest[Bones.FindBoneIndex(Bone)].GetLocation(); }
		bool Has(FName Bone) const { return Bones.FindBoneIndex(Bone) != INDEX_NONE; }

		const FReferenceSkeleton& Bones;
		TArray<FTransform> Rest;
		TArray<TArray<FVector>> Of;
	};

	/** De onde até onde os pontos vão nesta direção, sem as pontas. */
	FDoubleInterval Extent(const TArray<FVector>& Points, const FVector& Direction, double Skip)
	{
		TArray<double> Along;
		Along.Reserve(Points.Num());
		for (const FVector& Point : Points)
		{
			Along.Add(FVector::DotProduct(Point, Direction));
		}
		Along.Sort();
		const int32 Trim = FMath::FloorToInt32(Along.Num() * Skip);
		return { Along[Trim], Along[Along.Num() - 1 - Trim] };
	}

	double Middle(const FDoubleInterval& Range) { return (Range.Min + Range.Max) / 2.0; }

	/** A cápsula passa pelo meio da carne, não pelo osso. */
	bool Fit(const FFlesh& Flesh, const FMindRagdollShape& Shape, const FTransform& Bone, FKSphylElem& Out)
	{
		TArray<FVector> Points;
		for (const FName Name : Shape.Bones)
		{
			if (Flesh.Has(Name))
			{
				Points.Append(Flesh.Of[Flesh.Bones.FindBoneIndex(Name)]);
			}
		}
		if (Shape.Reach > 0.0f)
		{
			const FVector From = Flesh.At(Shape.Bones[0]);
			Points.RemoveAll([&](const FVector& Point) { return FVector::Dist(Point, From) > Shape.Reach; });
		}
		if (Points.Num() < MinVertices)
		{
			return false;
		}
		FVector Axis = Lateral;
		if (!Shape.Toward.IsNone())
		{
			Axis = (Flesh.At(Shape.Toward) - Flesh.At(Shape.Bones[0])).GetSafeNormal();
		}
		else if (!Shape.bAcross)
		{
			TArray<FVector3f> Single;
			Algo::Transform(Points, Single, [](const FVector& Point) { return FVector3f(Point); });
			Axis = FPhysicsAssetUtils::ComputeEigenVector(FPhysicsAssetUtils::ComputeCovarianceMatrix(Single)).GetSafeNormal();
		}
		FVector U, V;
		Axis.FindBestAxisVectors(U, V);
		const FDoubleInterval Length = Extent(Points, Axis, Shape.bOrnament ? 0.0 : SkipLength);
		const FDoubleInterval Wide = Extent(Points, U, Shape.bOrnament ? 0.0 : SkipWidth);
		const FDoubleInterval Deep = Extent(Points, V, Shape.bOrnament ? 0.0 : SkipWidth);
		Out.Radius = static_cast<float>(FMath::Clamp((Wide.Size() + Deep.Size()) / 4.0, MinRadius, FMath::Max(MinRadius, Length.Size() / 2.0)));
		Out.Length = static_cast<float>(FMath::Max(0.0, Length.Size() - 2.0 * Out.Radius));
		const FVector Center = Axis * Middle(Length) + U * Middle(Wide) + V * Middle(Deep);
		Out.SetTransform(FTransform(FRotationMatrix::MakeFromZX(Axis, U).ToQuat(), Center).GetRelativeTransform(Bone));
		if (Shape.bOrnament)
		{
			Out.SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Out.SetContributeToMass(false);
		}
		return true;
	}

	/** Nas duas partes, a junta tem o mesmo ponto e eixos que só coincidem no meio do alcance: os limites ficam iguais para os dois lados. */
	void Join(const FFlesh& Flesh, const FMindRagdollPart& Part, FConstraintInstance& Joint)
	{
		const FTransform& Child = Flesh.Rest[Flesh.Bones.FindBoneIndex(Part.Bone)];
		const FTransform& Parent = Flesh.Rest[Flesh.Bones.FindBoneIndex(Part.Parent)];
		const FVector At = Child.GetLocation();
		const FVector Along = Part.Tip.IsNone() ? FVector::UpVector : (Flesh.At(Part.Tip) - At).GetSafeNormal();

		FQuat Frame;
		FQuat ToMiddle = FQuat::Identity;
		FVector2D Reach = Part.Cone;
		float Twist = Part.Twist;
		if (Part.Bend.Y > 0.0)
		{
			const FVector Before = (At - Parent.GetLocation()).GetSafeNormal();
			const FVector Hinge = (Part.Hinge.IsZero() ? FVector::CrossProduct(Before, Along) : Part.Hinge).GetSafeNormal();
			const double Bent = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Before, Along), Hinge), FVector::DotProduct(Before, Along)));
			Frame = FRotationMatrix::MakeFromZX(Hinge, Along).ToQuat();
			ToMiddle = FQuat(Hinge, FMath::DegreesToRadians((Part.Bend.X + Part.Bend.Y) / 2.0 - Bent));
			Reach = FVector2D((Part.Bend.Y - Part.Bend.X) / 2.0, HingeSlack);
			Twist = HingeSlack;
		}
		else
		{
			Frame = FRotationMatrix::MakeFromXZ(Along, Lateral).ToQuat();
			if (!Part.Middle.IsZero())
			{
				ToMiddle = FQuat::FindBetweenNormals(Along, Part.Middle.GetSafeNormal());
			}
		}
		Joint.ConstraintBone1 = Part.Bone;
		Joint.ConstraintBone2 = Part.Parent;
		Joint.SetRefFrame(EConstraintFrame::Frame1, FTransform(Frame, At).GetRelativeTransform(Child));
		Joint.SetRefFrame(EConstraintFrame::Frame2, FTransform(ToMiddle * Frame, At).GetRelativeTransform(Parent));
		Joint.SetAngularSwing1Limit(ACM_Limited, static_cast<float>(Reach.X));
		Joint.SetAngularSwing2Limit(ACM_Limited, static_cast<float>(Reach.Y));
		Joint.SetAngularTwistLimit(ACM_Limited, Twist);
		// limite de osso, não de mola: o joelho não dobra para a frente
		Joint.SetSoftSwingLimitParams(false, 0.0f, 0.0f, 0.0f, 0.0f);
		Joint.SetSoftTwistLimitParams(false, 0.0f, 0.0f, 0.0f, 0.0f);
		// os músculos: quanto puxam para a pose do clipe é o jogo que diz (Enemies/MindRagdoll)
		Joint.SetAngularDriveMode(EAngularDriveMode::SLERP);
		Joint.SetOrientationDriveSLERP(true);
		Joint.SetAngularVelocityDriveSLERP(true);
		Joint.SetAngularDriveParams(0.0f, 0.0f, 0.0f);
	}
}

UPhysicsAsset* UMindCharacterLibrary::BuildRagdoll(USkeletalMesh* Mesh, const FString& Package, const TArray<FMindRagdollPart>& Parts)
{
	if (!Mesh)
	{
		return nullptr;
	}
	const FString Name = FPackageName::GetShortName(Package);
	UPhysicsAsset* Asset = LoadObject<UPhysicsAsset>(nullptr, *(Package + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Asset)
	{
		Asset = NewObject<UPhysicsAsset>(CreatePackage(*Package), *Name, RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Asset);
	}
	Asset->SkeletalBodySetups.Reset();
	Asset->ConstraintSetup.Reset();
	Asset->CollisionDisableTable.Reset();
	Asset->UpdateBodySetupIndexMap();

	const FFlesh Flesh(*Mesh);
	for (const FMindRagdollPart& Part : Parts)
	{
		if (!Flesh.Has(Part.Bone))
		{
			continue;
		}
		const FTransform& Bone = Flesh.Rest[Flesh.Bones.FindBoneIndex(Part.Bone)];
		TArray<FKSphylElem> Capsules;
		for (const FMindRagdollShape& Shape : Part.Shapes)
		{
			FKSphylElem Capsule;
			if (Fit(Flesh, Shape, Bone, Capsule))
			{
				Capsules.Add(Capsule);
			}
		}
		if (Capsules.IsEmpty())
		{
			continue;
		}
		const FPhysAssetCreateParams Params;
		USkeletalBodySetup& Body = *Asset->SkeletalBodySetups[FPhysicsAssetUtils::CreateNewBody(Asset, Part.Bone, Params)];
		Body.AggGeom.SphylElems = MoveTemp(Capsules);
		Body.DefaultInstance.SetMassOverride(Part.Mass);
		Body.DefaultInstance.LinearDamping = LinearDamping;
		Body.DefaultInstance.AngularDamping = AngularDamping;
		Body.InvalidatePhysicsData();
		Body.CreatePhysicsMeshes();
		if (Part.Parent.IsNone())
		{
			continue;
		}
		if (Asset->FindBodyIndex(Part.Parent) == INDEX_NONE)
		{
			UE_LOGF(LogMind, Error, "%ls: %ls se prende a %ls, que não tem corpo", *Name, *Part.Bone.ToString(), *Part.Parent.ToString());
			continue;
		}
		UPhysicsConstraintTemplate& Joint = *Asset->ConstraintSetup[FPhysicsAssetUtils::CreateNewConstraint(Asset, Part.Bone)];
		Join(Flesh, Part, Joint.DefaultInstance);
		Joint.SetDefaultProfile(Joint.DefaultInstance);
	}
	Asset->UpdateBodySetupIndexMap();
	Asset->UpdateBoundsBodiesArray();
	Asset->SetPreviewMesh(Mesh);
	Asset->MarkPackageDirty();
	Mesh->SetPhysicsAsset(Asset);
	Mesh->MarkPackageDirty();
	return Asset;
}
