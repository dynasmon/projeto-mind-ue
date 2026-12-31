#include "Characters/MindCharacterLibrary.h"

#include "AnimationRuntime.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2DArray.h"
#include "ImageUtils.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "LODUtilities.h"
#include "Misc/PackageName.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "ProjetoMindUE.h"
#include "SkeletalMeshAttributes.h"

namespace
{
	/** Pontos por cm² de pele em que os corpos são medidos. */
	constexpr double PointsPerArea = 2.0;
	/** Parte da pele de cada ponta que não conta: uma tira de couro solta não estica nem engorda a cápsula. */
	constexpr double SkipLength = 0.03;
	constexpr double SkipWidth = 0.08;
	constexpr double MinRadius = 1.5;
	/** Abaixo disto não há carne: é um osso de apoio. */
	constexpr int32 MinPoints = 24;
	/** Uma dobradiça também cede um pouco para os outros lados. */
	constexpr float HingeSlack = 4.0f;
	/** Freio do ar e das juntas, em 1/s: um corpo não balança como corda. */
	constexpr float LinearDamping = 0.05f;
	constexpr float AngularDamping = 1.2f;

	const FVector Lateral = FVector::XAxisVector;

	/** Malha na pose de descanso: onde cada osso está e os pontos da pele que ele leva mais que os outros. */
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
			const auto Owner = [&](FVertexID Vertex)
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
				return Bone;
			};
			// pontos espalhados por igual na pele: contar vértices daria mais peso a uma unha detalhada que à palma lisa
			double Owed = 0.0;
			int32 Count = 0;
			for (const FTriangleID Triangle : Source->Triangles().GetElementIDs())
			{
				const TArrayView<const FVertexID> Corners = Source->GetTriangleVertices(Triangle);
				const FVector A(Positions[Corners[0]]);
				const FVector B(Positions[Corners[1]]);
				const FVector C(Positions[Corners[2]]);
				for (Owed += FVector::CrossProduct(B - A, C - A).Size() / 2.0 * PointsPerArea; Owed >= 1.0; Owed -= 1.0)
				{
					// sequência de Roberts: cobre o triângulo sem sorteio, e a malha dá sempre o mesmo corpo
					++Count;
					double U = FMath::Frac(0.5 + Count * 0.7548776662466927);
					double V = FMath::Frac(0.5 + Count * 0.5698402909980532);
					if (U + V > 1.0)
					{
						U = 1.0 - U;
						V = 1.0 - V;
					}
					const int32 Nearest = 1.0 - U - V > FMath::Max(U, V) ? 0 : U > V ? 1 : 2;
					if (const int32 Bone = Owner(Corners[Nearest]); Of.IsValidIndex(Bone))
					{
						Of[Bone].Add(A + (B - A) * U + (C - A) * V);
					}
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
		if (Points.Num() < MinPoints)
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

bool UMindCharacterLibrary::BuildLevels(USkeletalMesh* Mesh, const TArray<FVector2D>& Levels, int32 RayTracingLevel)
{
	if (!Mesh || Levels.IsEmpty())
	{
		return false;
	}
	const ITargetPlatform* Platform = GetTargetPlatformManagerRef().GetRunningTargetPlatform();
	const int32 Count = Levels.Num() + 1;
	FScopedSkeletalMeshPostEditChange Scope(Mesh);
	// a primeira passada só cria os níveis, com as opções do motor; a segunda os refaz com as nossas
	FLODUtilities::RegenerateLOD(Mesh, Platform, 1);
	FLODUtilities::RegenerateLOD(Mesh, Platform, Count);
	if (Mesh->GetLODNum() != Count)
	{
		return false;
	}
	for (int32 Index = 0; Index < Levels.Num(); ++Index)
	{
		FSkeletalMeshLODInfo& Info = *Mesh->GetLODInfo(Index + 1);
		Info.ReductionSettings.TerminationCriterion = SMTC_NumOfTriangles;
		Info.ReductionSettings.NumOfTrianglesPercentage = Levels[Index].X;
		Info.ReductionSettings.BaseLOD = 0;
		Info.ScreenSize = Levels[Index].Y;
		// quem fica na fronteira entre dois níveis não pisca de um para o outro
		Info.LODHysteresis = 0.02f;
	}
	FLODUtilities::RegenerateLOD(Mesh, Platform, Count, true);
	Mesh->SetRayTracingMinLOD(RayTracingLevel);
	// medido com 18 inimigos: nestas malhas o Nanite custa 0,8 ms a mais que os níveis
	FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
	Nanite.bEnabled = false;
	Mesh->SetNaniteSettings(Nanite);
	Mesh->MarkPackageDirty();
	return true;
}

bool UMindCharacterLibrary::BuildStaticLevels(UStaticMesh* Mesh, const TArray<FVector2D>& Levels)
{
	if (!Mesh || Levels.IsEmpty())
	{
		return false;
	}
	Mesh->Modify();
	Mesh->SetNumSourceModels(Levels.Num() + 1);
	Mesh->SetAutoComputeLODScreenSize(false);
	Mesh->GetSourceModel(0).ScreenSize.Default = 1.0f;
	for (int32 Index = 0; Index < Levels.Num(); ++Index)
	{
		FStaticMeshSourceModel& Level = Mesh->GetSourceModel(Index + 1);
		Level.BuildSettings = Mesh->GetSourceModel(0).BuildSettings;
		Level.ReductionSettings.BaseLODModel = 0;
		Level.ReductionSettings.TerminationCriterion = EStaticMeshReductionTerimationCriterion::Triangles;
		Level.ReductionSettings.PercentTriangles = Levels[Index].X;
		Level.ScreenSize.Default = Levels[Index].Y;
	}
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return Mesh->GetNumLODs() == Levels.Num() + 1 && Mesh->GetNumTriangles(1) < Mesh->GetNumTriangles(0);
}

UTexture2DArray* UMindCharacterLibrary::BuildTextureArray(const FString& Package, const TArray<FString>& Files)
{
	TArray64<uint8> Pixels;
	int32 Side = 0;
	for (const FString& File : Files)
	{
		FImage Image;
		if (!FImageUtils::LoadImage(*File, Image))
		{
			UE_LOGF(LogMind, Error, "não leu %ls", *File);
			return nullptr;
		}
		Side = Side ? Side : Image.SizeX;
		if (Image.SizeX != Side || Image.SizeY != Side || Image.Format != ERawImageFormat::BGRA8)
		{
			UE_LOGF(LogMind, Error, "%ls: %d x %d, formato %d", *File, Image.SizeX, Image.SizeY, static_cast<int32>(Image.Format));
			return nullptr;
		}
		Pixels.Append(Image.RawData);
	}

	const FString Name = FPackageName::GetShortName(Package);
	UTexture2DArray* Asset = LoadObject<UTexture2DArray>(nullptr, *(Package + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Asset)
	{
		Asset = NewObject<UTexture2DArray>(CreatePackage(*Package), *Name, RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Asset);
	}
	Asset->PreEditChange(nullptr);
	Asset->Source.Init(Side, Side, Files.Num(), 1, TSF_BGRA8, Pixels.GetData());
	Asset->SRGB = false;
	Asset->CompressionSettings = TC_BC7;
	Asset->LODGroup = TEXTUREGROUP_CharacterNormalMap;
	Asset->AddressX = TA_Wrap;
	Asset->AddressY = TA_Wrap;
	Asset->PostEditChange();
	Asset->MarkPackageDirty();
	return Asset;
}
