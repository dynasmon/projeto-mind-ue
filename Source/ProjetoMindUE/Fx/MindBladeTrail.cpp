#include "Fx/MindBladeTrail.h"

#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Materials/MaterialInterface.h"

namespace
{
	/** Só o corte deixa rastro: a armada do golpe fica de fora. */
	constexpr double WindupShare = 0.42;
	constexpr double AfterHit = 0.13;
	/** O arco entre duas amostras é dividido a cada tantos radianos. */
	constexpr double StepAngle = 0.13;
	constexpr int32 MaxSteps = 14;
	/** O fio passa um pouco da ponta da lâmina, em cm. */
	constexpr double Overshoot = 5.0;

	/** Curva pelo método de Barry e Goldman, com os tempos de cada ponto contados a partir de `A`. */
	template <typename T>
	T Curve(const T& A, const T& B, const T& Before, const T& After, double K, double TimeB, double TimeBefore, double TimeAfter)
	{
		const double Time = K * TimeB;
		const auto Mix = [](const T& From, const T& To, double Share) { return From + (To - From) * Share; };
		const T A1 = Mix(Before, A, TimeBefore == 0.0 ? 0.0 : (Time - TimeBefore) / -TimeBefore);
		const T A2 = Mix(A, B, TimeB == 0.0 ? 0.5 : Time / TimeB);
		const T A3 = Mix(B, After, TimeAfter == TimeB ? 1.0 : (Time - TimeB) / (TimeAfter - TimeB));
		const T B1 = Mix(A1, A2, TimeB == TimeBefore ? 0.0 : (Time - TimeBefore) / (TimeB - TimeBefore));
		const T B2 = Mix(A2, A3, TimeAfter == 0.0 ? 1.0 : Time / TimeAfter);
		return Mix(B1, B2, TimeB == 0.0 ? 0.5 : Time / TimeB);
	}
}

UMindBladeTrail::UMindBladeTrail()
{
	// a conta da ribbon é por vértice: três coordenadas de textura levam a posição na fita e a cor
	TranslucencySortPriority = 1;
}

void UMindBladeTrail::OnRegister()
{
	Material = MindData::Catalog(TEXT("Fx")).Find<UMaterialInterface>(TEXT("blade_trail"));
	Super::OnRegister();
	PrecachePSOs();
}

void UMindBladeTrail::Begin(const FLinearColor& Tint, double Width, double From, double To, double Windup)
{
	Open(Tint, Width);
	BladeFrom = From;
	BladeTo = To;
	EmitFrom = Clock + Windup * WindupShare;
	EmitUntil = Clock + Windup + AfterHit;
}

void UMindBladeTrail::Open(const FLinearColor& Tint, double Width)
{
	Samples.Reset();
	Color = Tint;
	WidthScale = Width;
	EmitFrom = Clock;
	EmitUntil = UE_BIG_NUMBER;
}

void UMindBladeTrail::Wipe()
{
	Samples.Reset();
	Edge.Reset();
	SetRows({}, 0);
}

void UMindBladeTrail::Sample(const FTransform& Blade, const FVector& Center, bool bActive, double Delta)
{
	const FVector Up = Blade.GetUnitAxis(EAxis::Z);
	SampleLine(Blade.GetTranslation() + Up * BladeFrom, Blade.GetTranslation() + Up * BladeTo, Center, bActive, Delta);
}

void UMindBladeTrail::SampleLine(const FVector& Base, const FVector& Tip, const FVector& Center, bool bActive, double Delta)
{
	const FMindBladeTrailRules& Rules = MindData::Rules().BladeTrail;
	Clock += Delta;
	if (bActive && Clock >= EmitFrom && Clock < EmitUntil)
	{
		// amostras muito próximas viram uma só: pausa de impacto e taxas de quadros altas
		const bool bClose = Samples.Num() > 1 && FVector::DistSquared(Samples.Last(1).Tip, Tip) < FMath::Square(Rules.MinStep);
		(bClose ? Samples.Last() : Samples.AddDefaulted_GetRef()) = { Tip, Base, Center, Clock };
	}
	const int32 Expired = Algo::LowerBoundBy(Samples, Clock - Rules.Life, &FSample::Time);
	Samples.RemoveAt(0, Expired, EAllowShrinking::No);
	Rebuild();
}

/** A ponta é interpolada em direção e distância ao tronco: assim o arco não achata a 30 quadros por segundo. */
void UMindBladeTrail::Rebuild()
{
	const FMindBladeTrailRules& Rules = MindData::Rules().BladeTrail;
	const int32 Last = Samples.Num() - 1;
	Edge.Reset();
	if (Last < 2)
	{
		SetRows({}, 0);
		return;
	}

	TArray<FVector, TInlineAllocator<128>> Bases;
	TArray<double, TInlineAllocator<128>> Ages;
	for (int32 Index = 0; Index < Last; ++Index)
	{
		const FSample& A = Samples[Index];
		const FSample& B = Samples[Index + 1];
		const FSample& Before = Samples[FMath::Max(Index - 1, 0)];
		const FSample& After = Samples[FMath::Min(Index + 2, Last)];
		const double TimeB = B.Time - A.Time;
		const double TimeBefore = Before.Time - A.Time;
		const double TimeAfter = After.Time - A.Time;
		const FVector ArmA = A.Tip - A.Center;
		const FVector ArmB = B.Tip - B.Center;
		const FVector ArmBefore = Before.Tip - Before.Center;
		const FVector ArmAfter = After.Tip - After.Center;
		const double Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(ArmA.GetSafeNormal(), ArmB.GetSafeNormal()), -1.0, 1.0));
		const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Angle / StepAngle), 1, MaxSteps);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			const double K = static_cast<double>(Step) / Steps;
			const FVector Direction = Curve(ArmA.GetSafeNormal(), ArmB.GetSafeNormal(), ArmBefore.GetSafeNormal(), ArmAfter.GetSafeNormal(), K, TimeB, TimeBefore, TimeAfter).GetSafeNormal();
			const double Reach = Curve(ArmA.Size(), ArmB.Size(), ArmBefore.Size(), ArmAfter.Size(), K, TimeB, TimeBefore, TimeAfter);
			Edge.Add(FMath::Lerp(A.Center, B.Center, K) + Direction * (Reach + Overshoot * WidthScale));
			Bases.Add(Curve(A.Base, B.Base, Before.Base, After.Base, K, TimeB, TimeBefore, TimeAfter));
			Ages.Add(Clock - FMath::Lerp(A.Time, B.Time, K));
		}
	}
	const FSample& Head = Samples[Last];
	Edge.Add(Head.Tip + (Head.Tip - Head.Center).GetSafeNormal() * Overshoot * WidthScale);
	Bases.Add(Head.Base);
	Ages.Add(Clock - Head.Time);

	// as colunas se juntam no fio, que fica fino e liso mesmo quando a fita abre em leque
	const int32 Rows = Edge.Num();
	const int32 Columns = Rules.Columns.Num();
	const double Loose = FMath::Clamp((Clock - EmitUntil) / 0.05 + 0.4, 0.0, 1.0);
	TArray<FDynamicMeshVertex> Strip;
	Strip.Reserve(Rows * Columns);
	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const double Along = static_cast<double>(Row) / (Rows - 1);
		const FVector Base = FMath::Lerp(Edge[Row], Bases[Row], FMath::Lerp(0.30, 1.0, Along));
		for (int32 Column = 0; Column < Columns; ++Column)
		{
			const float Across = Rules.Columns[Column];
			FDynamicMeshVertex& Vertex = Strip.Emplace_GetRef(FVector3f(FMath::Lerp(Edge[Row], Base, static_cast<double>(Across))));
			Vertex.TextureCoordinate[0] = FVector2f(Along, Across);
			Vertex.TextureCoordinate[1] = FVector2f(Color.R, Color.G);
			Vertex.TextureCoordinate[2] = FVector2f(Color.B, 0.0f);
			Vertex.Color = FLinearColor(FMath::Clamp(Ages[Row] / Rules.Life, 0.0, 1.0), Along, Loose, 1.0f).ToFColor(false);
		}
	}
	SetRows(MoveTemp(Strip), Columns);
}
