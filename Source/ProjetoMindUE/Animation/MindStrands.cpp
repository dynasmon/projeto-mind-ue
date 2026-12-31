#include "Animation/MindStrands.h"

#include "Core/MindMath.h"

namespace
{
	constexpr double MaxStep = 1.0 / 120.0;
	/** Um salto maior que este entre dois quadros é teletransporte, não movimento. */
	constexpr double Teleport = 200.0;
	/** O corpo segura o fio, mas não o arremessa: o quanto uma ponta pode sair mais depressa do que entrou, em cm/s. */
	constexpr double MaxShove = 260.0;
	/** As costas onde uma capa pousa: meia largura e quanto recuam até a borda, em cm da malha. */
	constexpr double HalfWidth = 36.0;
	constexpr double Roundness = 15.0;
	/** Quanto elas ainda seguram o pano além da nuca, em cm da malha. */
	constexpr double Nape = 20.0;
	/** O quanto cada tira fica para o seu lado da vizinha, por mais que a barra torça: parte da distância modelada. */
	constexpr double KeepSide = 0.3;
}

void FMindStrands::Clear()
{
	Strands.Empty();
	Capsules.Empty();
	Backs.Empty();
	Last = FBody();
}

void FMindStrands::Add(const FBoneContainer& Bones, TConstArrayView<FCompactPoseBoneIndex> Chain)
{
	FStrand& Strand = Strands.AddDefaulted_GetRef();
	Strand.Bones = Chain;
	Strand.Origin = FMindPose::GetRest(Bones, Chain[0]).GetTranslation();
	for (int32 Index = 0; Index < Chain.Num(); ++Index)
	{
		const FTransform Rest = FMindPose::GetRest(Bones, Chain[Index]);
		const bool bLast = Index == Chain.Num() - 1;
		// a ponta segue a direção do último elo
		const FVector From = bLast && Index > 0 ? FMindPose::GetRest(Bones, Chain[Index - 1]).GetTranslation() : Rest.GetTranslation();
		const FVector To = bLast ? Rest.GetTranslation() : FMindPose::GetRest(Bones, Chain[Index + 1]).GetTranslation();
		const FVector Along = (To - From).GetSafeNormal();
		Strand.Axes.Add(Rest.GetRotation().UnrotateVector(Along));
		Strand.Lengths.Add(bLast ? Settings.TipLength : FVector::Dist(From, To));
		Strand.Rests.Add(Rest.GetTranslation() + Along * Strand.Lengths.Last());
	}
	Strand.Points.SetNumZeroed(Chain.Num());
	Strand.Speeds.SetNumZeroed(Chain.Num());
	Strand.OldPoints.SetNumZeroed(Chain.Num());
	Strand.RestPoints.SetNumZeroed(Chain.Num());
	Strand.Floors.Init(-UE_BIG_NUMBER, Chain.Num());
}

void FMindStrands::Drape(const FBoneContainer& Bones, TConstArrayView<FCompactPoseBoneIndex> Spine)
{
	Backs.Reset();
	for (const FCompactPoseBoneIndex Bone : Spine)
	{
		const FTransform Rest = FMindPose::GetRest(Bones, Bone);
		double Depth = TNumericLimits<double>::Max();
		for (const FStrand& Strand : Strands)
		{
			// a tira na altura deste osso; na malha o corpo olha para +Y
			FVector At = Strand.Origin;
			for (int32 Index = 0; Index < Strand.Rests.Num() && At.Z > Rest.GetTranslation().Z; ++Index)
			{
				const FVector Next = Strand.Rests[Index];
				At = FMath::Lerp(At, Next, FMath::Clamp((At.Z - Rest.GetTranslation().Z) / (At.Z - Next.Z), 0.0, 1.0));
			}
			Depth = FMath::Min(Depth, Rest.GetTranslation().Y - At.Y);
		}
		Backs.Add({ Bone, Rest.GetRotation().UnrotateVector(-FVector::YAxisVector), Depth + Settings.Radius });
	}
}

void FMindStrands::FBody::Push(FVector& Point, const FVector& Fallback) const
{
	for (const FWorldCapsule& Capsule : Capsules)
	{
		const FVector Axis = FMath::ClosestPointOnSegment(Point, Capsule.A, Capsule.B);
		const FVector Away = Point - Axis;
		if (Away.SizeSquared() >= FMath::Square(Capsule.Radius))
		{
			continue;
		}
		if (Capsule.Behind.IsZero())
		{
			Point = Axis + Away.GetSafeNormal(UE_SMALL_NUMBER, Fallback) * Capsule.Radius;
			continue;
		}
		const double Now = Away | Capsule.Behind;
		Point += Capsule.Behind * (FMath::Sqrt(FMath::Square(Capsule.Radius) - (Away - Capsule.Behind * Now).SizeSquared()) - Now);
	}
}

void FMindStrands::FBody::Hold(FVector& Point) const
{
	double Nearest = TNumericLimits<double>::Max();
	FVector Fix = FVector::ZeroVector;
	for (int32 Index = 1; Index < Line.Num(); ++Index)
	{
		const FVector Along = Line[Index] - Line[Index - 1];
		const FVector Across = ((Out[Index - 1] + Out[Index]) ^ Along).GetSafeNormal();
		const double Aside = (Point - Line[Index - 1]) | Across;
		const FVector Flat = Point - Across * Aside;
		const double Reach = ((Flat - Line[Index - 1]) | Along) / Along.SizeSquared();
		const double Share = FMath::Clamp(Reach, 0.0, 1.0);
		const FVector Away = Flat - (Line[Index - 1] + Along * Share);
		if (Away.SizeSquared() < Nearest)
		{
			Nearest = Away.SizeSquared();
			FVector Normal = FMath::Lerp(Out[Index - 1], Out[Index], Share);
			double Firm = 1.0;
			if (Index == 1 && Share == 0.0)
			{
				// abaixo do quadril as costas acabaram: por mais que o corpo se curve, dali o pano cai a prumo; de quem está deitado, nada mais o segura
				Normal.Z = 0.0;
				Firm = FMath::Clamp(2.0 * Along.Z / Along.Size(), 0.0, 1.0);
			}
			else if (Index == Line.Num() - 1 && Reach > 1.0)
			{
				// passada a nuca também: a capa que voou por cima da cabeça cai para a frente
				Firm = FMath::Max(0.0, 1.0 - (Reach - 1.0) * Along.Size() / (Nape * Scale));
			}
			Normal.Normalize();
			// para os lados as costas arredondam e acabam
			const double Side = FMath::Square(Aside / (HalfWidth * Scale));
			const double Inside = Side < 1.0 ? -(Away | Normal) - Roundness * Scale * (1.0 - FMath::Sqrt(1.0 - Side)) : 0.0;
			Fix = Normal * FMath::Max(0.0, Inside) * Firm;
		}
	}
	Point += Fix;
}

void FMindStrands::Land(FVector& Point, const FVector& Joint, double Length, double Floor)
{
	if (Point.Z < Floor)
	{
		const double Drop = FMath::Clamp(Joint.Z - Floor, -Length, Length);
		const FVector Way = MindMath::Flat(Point - Joint).GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);
		Point = Joint + Way * FMath::Sqrt(Length * Length - Drop * Drop) - FVector(0.0, 0.0, Drop);
	}
}

FMindStrands::FBody FMindStrands::FBody::Toward(const FBody& To, double Share) const
{
	FBody Between = To;
	for (int32 Index = 0; Index < Capsules.Num(); ++Index)
	{
		Between.Capsules[Index].A = FMath::Lerp(Capsules[Index].A, To.Capsules[Index].A, Share);
		Between.Capsules[Index].B = FMath::Lerp(Capsules[Index].B, To.Capsules[Index].B, Share);
	}
	for (int32 Index = 0; Index < Line.Num(); ++Index)
	{
		Between.Line[Index] = FMath::Lerp(Line[Index], To.Line[Index], Share);
	}
	return Between;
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

FVector FMindStrands::Unfold(const FVector& Way, const FVector& Above, const FBody& Body) const
{
	const double Along = Way | Above;
	if (Body.bFallen || Above.IsZero() || Along >= Settings.Fold)
	{
		return Way;
	}
	FVector Side, Other;
	Above.FindBestAxisVectors(Side, Other);
	return Above * Settings.Fold + (Way - Above * Along).GetSafeNormal(UE_SMALL_NUMBER, Side) * FMath::Sqrt(1.0 - FMath::Square(Settings.Fold));
}

void FMindStrands::Step(FStrand& Strand, TConstArrayView<FQuat> Local, const FBody& Body, const FVector& Wind, double Delta) const
{
	const int32 Count = Strand.Bones.Num();
	FVector Joint = Strand.Root.GetTranslation();
	FVector Above = FVector::ZeroVector;
	FQuat Rotation = Strand.Root.GetRotation();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Rotation = Index > 0 ? Rotation * Local[Index] : Rotation;
		const FVector RestDirection = Rotation.RotateVector(Strand.Axes[Index]);
		const double Length = Strand.Lengths[Index] * Body.Scale;
		const FVector Rest = Joint + RestDirection * Length;
		const FVector RestSpeed = (Rest - Strand.RestPoints[Index]) / Delta;
		Strand.RestPoints[Index] = Rest;

		FVector& Point = Strand.Points[Index];
		FVector& Speed = Strand.Speeds[Index];
		Strand.OldPoints[Index] = Point;
		const double Stiffness = FMath::Lerp(Settings.RootStiffness, Settings.TipStiffness, Count > 1 ? static_cast<double>(Index) / (Count - 1) : 0.0);
		// a mecha segue o osso; o pano segue o passo, porque o balanço do peito o jogaria para cima
		const FVector Carry = Backs.IsEmpty() ? RestSpeed : Body.Speed;
		FVector Force = (Rest - Point) * Stiffness + Carry * Settings.Damping + Wind * Settings.AirDrag - FVector(0.0, 0.0, Settings.Gravity);
		const FVector Way = (Point - Joint).GetSafeNormal();
		if (Body.bFallen && Way.Z > 0.0)
		{
			// uma haste se equilibra em pé; o pano não: dobra para o lado em que já pende
			Force += MindMath::Flat(Way).GetSafeNormal(0.01, MindMath::Flat(RestDirection).GetSafeNormal()) * (Settings.Gravity * Way.Z);
		}
		Speed = (Speed + Strand.Frame + Force * Delta) / (1.0 + (Settings.Damping + Settings.AirDrag) * Delta);
		Point += Speed * Delta;

		const auto KeepLength = [&] { Point = Joint + Unfold((Point - Joint).GetSafeNormal(UE_SMALL_NUMBER, RestDirection), Above, Body) * Length; };
		KeepLength();
		Body.Push(Point, RestDirection);
		KeepLength();
		Body.Hold(Point);
		Point.Z = FMath::Max(Point.Z, Strand.Floors[Index]);
		KeepLength();
		Land(Point, Joint, Length, Strand.Floors[Index]);
		Rotation = MindMath::Swing(RestDirection, Point - Joint) * Rotation;
		Above = (Point - Joint).GetSafeNormal();
		Joint = Point;
	}
}

void FMindStrands::Sew(const FBody& Body)
{
	const double Scale = Body.Scale;
	const auto Slack = [&](const FVector& Across, const FVector& Rest) { return Across * (Settings.Weave * (1.0 - Rest.Size() * Scale / FMath::Max(Across.Size(), 1.0))); };
	for (int32 Index = 0; Index < Strands[0].Points.Num(); ++Index)
	{
		for (int32 Which = 1; Which < Strands.Num(); ++Which)
		{
			FStrand& Left = Strands[Which - 1];
			FStrand& Right = Strands[Which];
			const FVector Apart = Right.Points[Index] - Left.Points[Index];
			const double Rest = FVector::Dist(Right.Rests[Index], Left.Rests[Index]) * Scale;
			// só a distância não basta: duas tiras que se cruzassem ficariam torcidas para sempre, cada uma no lugar da outra. Quem diz o lado são os ombros
			const FVector Side = (Right.Root.GetTranslation() - Left.Root.GetTranslation()).GetSafeNormal();
			const FVector Wanted = (Apart + Side * FMath::Max(0.0, KeepSide * Rest - (Apart | Side))).GetSafeNormal(UE_SMALL_NUMBER, Side) * Rest;
			const FVector Fix = (Apart - Wanted) * (Settings.Weave * 0.5);
			Left.Points[Index] += Fix;
			Right.Points[Index] -= Fix;
			// a de cima já está no lugar: só a de baixo cede, e só quando a diagonal estica
			const auto Brace = [&](const FStrand& Above, FStrand& Below)
			{
				const FVector Across = Below.Points[Index] - (Index > 0 ? Above.Points[Index - 1] : Above.Root.GetTranslation());
				const FVector Rest = Below.Rests[Index] - (Index > 0 ? Above.Rests[Index - 1] : Above.Origin);
				if (Across.SizeSquared() > Rest.SizeSquared() * FMath::Square(Scale))
				{
					Below.Points[Index] -= Slack(Across, Rest);
				}
			};
			Brace(Left, Right);
			Brace(Right, Left);
		}
		for (FStrand& Strand : Strands)
		{
			const FVector Joint = Index > 0 ? Strand.Points[Index - 1] : Strand.Root.GetTranslation();
			const FVector Above = Index > 0 ? (Joint - (Index > 1 ? Strand.Points[Index - 2] : Strand.Root.GetTranslation())).GetSafeNormal() : FVector::ZeroVector;
			const double Length = Strand.Lengths[Index] * Scale;
			Strand.Points[Index] = Joint + Unfold((Strand.Points[Index] - Joint).GetSafeNormal(UE_SMALL_NUMBER, -FVector::ZAxisVector), Above, Body) * Length;
			Land(Strand.Points[Index], Joint, Length, Strand.Floors[Index]);
		}
	}
}

void FMindStrands::Settle(FStrand& Strand, const FVector& From, double Delta) const
{
	const double Pull = (Strand.Root.GetTranslation() - From).Size() / Delta + MaxShove;
	for (int32 Index = 0; Index < Strand.Points.Num(); ++Index)
	{
		FVector& Speed = Strand.Speeds[Index];
		Speed = ((Strand.Points[Index] - Strand.OldPoints[Index]) / Delta).GetClampedToMaxSize(FMath::Max(Speed.Size(), Pull)) - Strand.Frame;
	}
}

TArray<FVector> FMindStrands::GetPoints(double Ahead) const
{
	TArray<FVector> Result;
	for (const FStrand& Strand : Strands)
	{
		for (int32 Index = 0; Index < Strand.Points.Num(); ++Index)
		{
			Result.Add(Strand.Points[Index] + (Strand.Speeds[Index] + Strand.Frame) * Ahead);
		}
	}
	return Result;
}

void FMindStrands::Simulate(FMindPose& Pose, const FTransform& ToWorld, const FVector& Wind, double Delta, TConstArrayView<double> Grounds)
{
	const double Scale = ToWorld.GetScale3D().X;
	FBody Body;
	Body.Scale = Scale;
	Body.bFallen = !Grounds.IsEmpty();
	if (!Backs.IsEmpty())
	{
		// só o pano pesado chega ao chão
		int32 Which = 0;
		for (FStrand& Strand : Strands)
		{
			for (double& Floor : Strand.Floors)
			{
				Floor = (Body.bFallen ? Grounds[Which++] : ToWorld.GetTranslation().Z) + Settings.Radius;
			}
		}
	}
	const FVector Stride = ToWorld.GetTranslation() - LastPlace;
	const bool bJumped = Stride.SizeSquared() > FMath::Square(Teleport);
	LastPlace = ToWorld.GetTranslation();
	Body.Speed = Delta > UE_SMALL_NUMBER && !bJumped ? Stride / Delta : FVector::ZeroVector;
	for (const FBack& Back : Backs)
	{
		const FTransform Bone = Pose.Get(Back.Bone) * ToWorld;
		Body.Out.Add(Bone.GetRotation().RotateVector(Back.Out));
		Body.Line.Add(Bone.GetTranslation() + Body.Out.Last() * Back.Depth * Scale);
	}
	// de pé, as pernas seguram o pano para trás; caído, para o lado das costas
	const FVector Rear = Body.bFallen ? Body.Out[0] : -ToWorld.GetUnitAxis(EAxis::Y);
	for (const FMindBoneCapsule& Capsule : Capsules)
	{
		const FTransform Bone = Pose.Get(Capsule.Bone) * ToWorld;
		const FVector Half(0.0, 0.0, Capsule.HalfLength);
		const FVector A = Bone.TransformPosition(Capsule.Center - Half);
		const FVector B = Bone.TransformPosition(Capsule.Center + Half);
		const FVector Behind = Backs.IsEmpty() ? FVector::ZeroVector : FVector::VectorPlaneProject(Rear, (B - A).GetSafeNormal()).GetSafeNormal();
		Body.Capsules.Add({ A, B, (Capsule.Radius + Settings.Radius) * Scale, Behind });
	}

	TArray<FPlay, TInlineAllocator<4>> Plays;
	for (FStrand& Strand : Strands)
	{
		// a pose animada de cada osso em relação ao anterior é a forma de repouso
		FPlay& Play = Plays.AddDefaulted_GetRef();
		FTransform Above = Pose.Get(Strand.Bones[0]);
		Play.From = Strand.Root;
		Play.To = Above * ToWorld;
		Play.Local.Add(FQuat::Identity);
		for (int32 Index = 1; Index < Strand.Bones.Num(); ++Index)
		{
			const FTransform Bone = Pose.Get(Strand.Bones[Index]);
			Play.Local.Add(Above.GetRotation().Inverse() * Bone.GetRotation());
			Above = Bone;
		}
		if (!Strand.bAwake || FVector::DistSquared(Play.From.GetTranslation(), Play.To.GetTranslation()) > FMath::Square(Teleport))
		{
			Reset(Strand, Play.To, Play.Local, Scale);
		}
		else
		{
			Play.bMoves = Delta > UE_SMALL_NUMBER;
		}
	}

	if (bJumped)
	{
		Last = Body;
	}
	const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Delta / MaxStep), 1, 8);
	const bool bAll = !Plays.ContainsByPredicate([](const FPlay& Play) { return !Play.bMoves; });
	for (int32 Index = 1; Index <= Steps; ++Index)
	{
		const double Share = static_cast<double>(Index) / Steps;
		const FBody Now = Last.Toward(Body, Share);
		TArray<FVector, TInlineAllocator<16>> From;
		for (int32 Which = 0; Which < Strands.Num(); ++Which)
		{
			const FPlay& Play = Plays[Which];
			From.Add(Strands[Which].Root.GetTranslation());
			if (Play.bMoves)
			{
				FStrand& Strand = Strands[Which];
				Strand.Root.Blend(Play.From, Play.To, static_cast<float>(Share));
				Strand.Frame = (Strand.Root.GetTranslation() - From[Which]) / (Delta / Steps) * Settings.Follow;
				Step(Strand, Play.Local, Now, Wind, Delta / Steps);
			}
		}
		if (bAll && Settings.Weave > 0.0)
		{
			Sew(Now);
		}
		for (int32 Which = 0; Which < Strands.Num(); ++Which)
		{
			if (Plays[Which].bMoves)
			{
				Settle(Strands[Which], From[Which], Delta / Steps);
			}
		}
	}

	Last = Body;

	for (int32 Which = 0; Which < Strands.Num(); ++Which)
	{
		FStrand& Strand = Strands[Which];
		FVector Joint = Plays[Which].To.GetTranslation();
		for (int32 Index = 0; Index < Strand.Bones.Num(); ++Index)
		{
			const FQuat Rotation = Pose.Get(Strand.Bones[Index]).GetRotation();
			const FVector Now = Rotation.RotateVector(Strand.Axes[Index]);
			Pose.Rotate(Strand.Bones[Index], MindMath::Swing(Now, ToWorld.InverseTransformVectorNoScale(Strand.Points[Index] - Joint)));
			Joint = Strand.Points[Index];
		}
	}
}
