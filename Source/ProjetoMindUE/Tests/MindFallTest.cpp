#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/MindTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/MindMath.h"
#include "Core/MindStage.h"
#include "Data/MindEnemyData.h"
#include "Enemies/MindEnemy.h"
#include "Horde/MindHorde.h"
#include "Player/MindHero.h"

namespace
{
	const TCHAR* const Classes[] = { TEXT("goblin_ladino"), TEXT("goblin_lanceiro"), TEXT("goblin_xama"), TEXT("ork_bruto"), TEXT("ork_berserker"), TEXT("ork_chefe") };
	const FName Parts[] = { TEXT("pelvis"), TEXT("spine_03"), TEXT("head"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r"), TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r") };
	/** Pares que o esqueleto mantém sempre à mesma distância. */
	const TPair<FName, FName> Links[] = {
		{ TEXT("spine_03"), TEXT("head") }, { TEXT("upperarm_l"), TEXT("lowerarm_l") }, { TEXT("upperarm_r"), TEXT("lowerarm_r") }, { TEXT("lowerarm_l"), TEXT("hand_l") }, { TEXT("lowerarm_r"), TEXT("hand_r") },
		{ TEXT("thigh_l"), TEXT("calf_l") }, { TEXT("thigh_r"), TEXT("calf_r") }, { TEXT("calf_l"), TEXT("foot_l") }, { TEXT("calf_r"), TEXT("foot_r") } };

	/** Um de cada classe, em fila, de pé e sem atacar. */
	struct FRow
	{
		explicit FRow(FMindArena& InArena, double Settle = 1.5) : Arena(InArena)
		{
			UMindHorde& Horde = UMindHorde::Get(Arena.World());
			for (int32 Index = 0; Index < static_cast<int32>(std::size(Classes)); ++Index)
			{
				AMindEnemy& Enemy = Horde.Spawn(Classes[Index], FVector((Index - 2.5) * 700.0, 0.0, 0.0), FVector(0.0, 1.0, 0.0));
				Enemy.Wait(99.0);
				Enemies.Add(&Enemy);
			}
			Arena.Run(Settle);
			for (const AMindEnemy* Enemy : Enemies)
			{
				TArray<double>& Lengths = Rest.AddDefaulted_GetRef();
				for (const auto& [From, To] : Links)
				{
					Lengths.Add(FVector::Dist(Enemy->GetBone(From), Enemy->GetBone(To)));
				}
			}
		}

		double Lowest(int32 Index, FString& Which) const
		{
			double Low = DBL_MAX;
			for (const FName Part : Parts)
			{
				if (const double Z = Enemies[Index]->GetBone(Part).Z; Z < Low)
				{
					Low = Z;
					Which = FString::Printf(TEXT("%s de %s"), *Part.ToString(), Classes[Index]);
				}
			}
			return Low;
		}

		/** Maior diferença, em fração, entre a distância de dois ossos agora e com o inimigo vivo. */
		double Stretch(int32 Index) const
		{
			double Worst = 0.0;
			for (int32 Link = 0; Link < static_cast<int32>(std::size(Links)); ++Link)
			{
				Worst = FMath::Max(Worst, FMath::Abs(FVector::Dist(Enemies[Index]->GetBone(Links[Link].Key), Enemies[Index]->GetBone(Links[Link].Value)) / Rest[Index][Link] - 1.0));
			}
			return Worst;
		}

		FMindArena& Arena;
		TArray<AMindEnemy*> Enemies;
		TArray<TArray<double>> Rest;
	};

	/** Uma escadaria como a da catedral, descendo para +Y: cinco degraus de 16 cm, com o alto em Y -300. */
	struct FStairs
	{
		static constexpr double Deep = 60.0;
		static constexpr double High = 16.0;
		static constexpr int32 Count = 5;

		explicit FStairs(FMindArena& Arena)
		{
			for (int32 Step = 1; Step <= Count; ++Step)
			{
				Arena.AddBox(FVector(0.0, -300.0 - Deep * Step / 2.0, 0.0), FVector(6000.0, 600.0 - Deep * Step, High * Step), TEXT("Praca"));
			}
		}

		static double Floor(const FVector& At) { return At.Y < -600.0 ? 0.0 : High * FMath::Clamp(FMath::FloorToDouble(-At.Y / Deep), 0.0, static_cast<double>(Count)); }

		/** Quanto um ponto está dentro da pedra: até sair por cima ou pela frente do degrau, o que for mais perto. */
		static double Inside(const FVector& At)
		{
			double Way = Floor(At) - At.Z;
			for (double Ahead = 0.0; Ahead < Way; Ahead += 0.5)
			{
				if (Floor(At + FVector(0.0, Ahead, 0.0)) <= At.Z)
				{
					Way = Ahead;
				}
			}
			return FMath::Max(0.0, Way);
		}
	};

	void Kill(AMindEnemy& Enemy, EMindHitKind Kind, const FVector& Direction, double Lift = 0.0)
	{
		Enemy.GetTarget().Strike({ 99999, Kind, Lift, Enemy.GetTarget().GetCenter(), Direction });
	}

	/** O barulho da queda e a sombra: quando aconteceram, em segundos desde a morte. */
	struct FTimes
	{
		explicit FTimes(FRow& Row)
		{
			Fell.SetNum(Row.Enemies.Num());
			Faded.SetNum(Row.Enemies.Num());
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				Row.Enemies[Index]->OnFell.AddLambda([this, Index](AMindEnemy&, const FVector&, double) { Fell[Index].Add(Now); });
				Row.Enemies[Index]->OnFaded.AddLambda([this, Index](AMindEnemy&) { Faded[Index].Add(Now); });
			}
		}

		double Now = 0.0;
		TArray<TArray<double>> Fell;
		TArray<TArray<double>> Faded;
	};

	TArray<FVector> Pose(const AMindEnemy& Enemy)
	{
		TArray<FVector> Result;
		for (const FName Part : Parts)
		{
			Result.Add(Enemy.GetBone(Part));
		}
		return Result;
	}

	/** Por quanto tempo seguido algo passa do limite, em segundos: na batida um quadro escapa, e ninguém o vê. */
	struct FStreak
	{
		void Add(double Value, double Delta)
		{
			Now = Value > Limit ? Now + Delta : 0.0;
			Longest = FMath::Max(Longest, Now);
			Most = FMath::Max(Most, Value);
		}

		double Limit;
		double Now = 0.0;
		double Longest = 0.0;
		double Most = 0.0;
	};

	double Farthest(const TArray<FVector>& A, const TArray<FVector>& B)
	{
		double Most = 0.0;
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			Most = FMath::Max(Most, FVector::Dist(A[Index], B[Index]));
		}
		return Most;
	}
}

/** Quem morre cai como corpo: para o lado do golpe, inteiro e sem atravessar o chão, em qualquer taxa de quadros. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindFallTest, "ProjetoMind.Inimigos.Queda", MindGameTestFlags)
bool FMindFallTest::RunTest(const FString&)
{
	for (const EMindHitKind Kind : { EMindHitKind::Normal, EMindHitKind::Heavy })
	{
		for (const double Rate : MindTestRates)
		{
			FMindArena Arena(*this, Rate, false);
			Arena.Reset(FVector(0.0, 2500.0, 0.0));
			FRow Row(Arena);
			TArray<FVector> From;
			TArray<FVector> Way;
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				Way.Add(FRotator(0.0, 90.0 * Index + 20.0, 0.0).Vector());
				From.Add(Row.Enemies[Index]->GetBone(TEXT("pelvis")));
				Kill(*Row.Enemies[Index], Kind, Way[Index]);
			}
			FString Report;
			FStreak Stretched{ 0.13 };
			double Settled = 0.0;
			double Deepest = 0.0;
			FString DeepestPart;
			TArray<double> Heads;
			for (const double Until : { 0.3, 0.6, 1.0 })
			{
				for (int32 Left = FMath::RoundToInt32((Until - (Until == 0.3 ? 0.0 : Until == 0.6 ? 0.3 : 0.6)) * Rate); Left > 0; --Left)
				{
					Arena.Step();
					double Stretch = 0.0;
					for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
					{
						Stretch = FMath::Max(Stretch, Row.Stretch(Index));
						FString Part;
						if (const double Low = Row.Lowest(Index, Part); Low < Deepest)
						{
							Deepest = Low;
							DeepestPart = Part;
						}
					}
					Stretched.Add(Stretch, 1.0 / Rate);
				}
				for (const AMindEnemy* Enemy : Row.Enemies)
				{
					Heads.Add(Enemy->GetBone(TEXT("head")).Z / Enemy->GetData().Tall);
				}
			}
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				const FVector Moved = Row.Enemies[Index]->GetBone(TEXT("pelvis")) - From[Index];
				const double Along = FVector::DotProduct(MindMath::Flat(Moved), Way[Index]);
				Report += FString::Printf(TEXT(" | %s %.0f, lado %.0f, cabeça %.2f %.2f %.2f"), Classes[Index], Along, FVector::DotProduct(MindMath::Flat(Moved), FVector(-Way[Index].Y, Way[Index].X, 0.0)), Heads[Index], Heads[Index + 6], Heads[Index + 12]);
				// o senhor da guerra, de armadura inteira, às vezes desaba no lugar, de joelhos; contra o golpe ninguém cai
				const double Least = FCString::Strcmp(Classes[Index], TEXT("ork_chefe")) == 0 ? -25.0 : 15.0;
				Arena.Check(!Moved.ContainsNaN() && Along > Least, FString(Classes[Index]) + TEXT(" cai para o lado do golpe"), FString::SanitizeFloat(Along));
				Arena.Check(Heads[Index + 12] < 0.45, FString(Classes[Index]) + TEXT(" termina no chão"), FString::SanitizeFloat(Heads[Index + 12]));
				Settled = FMath::Max(Settled, Row.Stretch(Index));
			}
			// na batida uma junta abre um ou dois centímetros por um quadro; no chão, só o pescoço dobrado muda a distância da cabeça ao peito
			Arena.Check(Stretched.Longest < 0.035 && Stretched.Most < 0.25 && Settled < 0.06, TEXT("o corpo não estica"), FString::Printf(TEXT("%.3f caindo, por %.3f s, e %.3f no chão"), Stretched.Most, Stretched.Longest, Settled));
			Arena.Check(Deepest > -6.0, TEXT("o corpo não atravessa o chão"), FString::Printf(TEXT("%.1f cm, %s"), Deepest, *DeepestPart));
			AddInfo(FString::Printf(TEXT("valores %s a %.0f quadros por segundo: estica %.1f%% e no chão %.1f%%, mais fundo %.1f cm%s"), Kind == EMindHitKind::Heavy ? TEXT("golpe forte") : TEXT("golpe leve"), Rate, 100.0 * Stretched.Most, 100.0 * Settled, Deepest, *Report));
		}
	}
	return true;
}

/** Na escadaria o corpo se acomoda nos degraus; contra a parede, não entra nela; arremessado, sobe, cai e só então vira sombra. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindFallPlaceTest, "ProjetoMind.Inimigos.QuedaNoCenario", MindGameTestFlags)
bool FMindFallPlaceTest::RunTest(const FString&)
{
	for (const double Rate : { 30.0, 60.0, 144.0 })
	{
		// a escadaria da catedral, descendo para +Y
		{
			FMindArena Arena(*this, Rate, false);
			Arena.Reset(FVector(0.0, 2500.0, 0.0));
			const FStairs Stairs(Arena);
			FRow Row(Arena);
			for (AMindEnemy* Enemy : Row.Enemies)
			{
				Enemy->PlaceAt(FVector(Enemy->GetFeet().X, -340.0, FStairs::High * FStairs::Count), 90.0);
			}
			Arena.Run(0.3);
			for (AMindEnemy* Enemy : Row.Enemies)
			{
				Kill(*Enemy, EMindHitKind::Heavy, FVector(0.0, 1.0, 0.0));
			}
			double Sunk = 0.0;
			for (int32 Left = FMath::RoundToInt32(1.1 * Rate); Left > 0; --Left)
			{
				Arena.Step();
				for (const AMindEnemy* Enemy : Row.Enemies)
				{
					for (const FVector& Bone : Pose(*Enemy))
					{
						Sunk = FMath::Max(Sunk, FStairs::Inside(Bone));
					}
				}
			}
			FString Report;
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				double Above = 0.0;
				FBox Size(ForceInit);
				for (const FVector& Bone : Pose(*Row.Enemies[Index]))
				{
					Size += Bone;
				}
				for (const TCHAR* Middle : { TEXT("pelvis"), TEXT("spine_03"), TEXT("head") })
				{
					const FVector Bone = Row.Enemies[Index]->GetBone(Middle);
					Above = FMath::Max(Above, (Bone.Z - FStairs::Floor(Bone)) / Row.Enemies[Index]->GetData().Tall);
				}
				Report += FString::Printf(TEXT(" | %s de Y %.0f a %.0f, até %.2f da altura"), Classes[Index], Size.Min.Y, Size.Max.Y, Above);
				// o senhor da guerra às vezes desaba sentado no degrau; de pé, a cabeça dele estaria a 0,9 da altura
				const double Most = FCString::Strcmp(Classes[Index], TEXT("ork_chefe")) == 0 ? 0.55 : 0.45;
				Arena.Check(Above < Most, FString(Classes[Index]) + TEXT(" fica deitado na escada"), FString::SanitizeFloat(Above));
			}
			Arena.Check(Sunk < 5.0, TEXT("ninguém afunda no degrau"), FString::SanitizeFloat(Sunk));
			AddInfo(FString::Printf(TEXT("valores na escada a %.0f quadros por segundo: afunda %.1f cm%s"), Rate, Sunk, *Report));
		}

		// contra a parede
		{
			FMindArena Arena(*this, Rate);
			Arena.Reset(FVector(-1500.0, 0.0, 0.0));
			FRow Row(Arena);
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				Row.Enemies[Index]->PlaceAt(FVector(FMindArena::WallX - Row.Enemies[Index]->GetData().Radius - 5.0, (Index - 2.5) * 500.0, 0.0), 0.0);
			}
			Arena.Run(0.3);
			for (AMindEnemy* Enemy : Row.Enemies)
			{
				Kill(*Enemy, EMindHitKind::Heavy, FVector::ForwardVector);
			}
			Arena.Run(0.6);
			double Past = -1000.0;
			double Back = 0.0;
			for (int32 Left = FMath::RoundToInt32(0.5 * Rate); Left > 0; --Left)
			{
				Arena.Step();
				for (const AMindEnemy* Enemy : Row.Enemies)
				{
					for (const FVector& Bone : Pose(*Enemy))
					{
						Past = FMath::Max(Past, Bone.X - FMindArena::WallX);
					}
					Back = FMath::Max(Back, FMindArena::WallX - Enemy->GetBone(TEXT("pelvis")).X);
				}
			}
			Arena.Check(Past < 6.0, TEXT("ninguém entra na parede"), FString::SanitizeFloat(Past));
			Arena.Check(Back < 330.0, TEXT("a parede não cospe o corpo"), FString::SanitizeFloat(Back));
			AddInfo(FString::Printf(TEXT("valores na parede a %.0f quadros por segundo: o osso mais fundo a %.1f cm dela, o quadril mais longe a %.0f cm"), Rate, Past, Back));
		}

		// arremessado
		{
			FMindArena Arena(*this, Rate, false);
			Arena.Reset(FVector(0.0, 2500.0, 0.0));
			FRow Row(Arena);
			FTimes Times(Row);
			TArray<double> From;
			TArray<double> Top;
			for (AMindEnemy* Enemy : Row.Enemies)
			{
				Top.Add(From.Add_GetRef(Enemy->GetBone(TEXT("pelvis")).Z));
				Kill(*Enemy, EMindHitKind::Heavy, FVector(0.0, -1.0, 0.0), 600.0);
			}
			for (int32 Left = FMath::RoundToInt32(1.75 * Rate); Left > 0; --Left)
			{
				Arena.Step();
				Times.Now += 1.0 / Rate;
				for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
				{
					Top[Index] = FMath::Max(Top[Index], Row.Enemies[Index]->GetBone(TEXT("pelvis")).Z);
				}
			}
			FString Report;
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				const FString Name = Classes[Index];
				Arena.Check(Times.Fell[Index].Num() == 1, Name + TEXT(" faz um barulho só ao cair"), FString::FromInt(Times.Fell[Index].Num()));
				Arena.Check(Times.Faded[Index].Num() == 1, Name + TEXT(" vira sombra uma vez"), FString::FromInt(Times.Faded[Index].Num()));
				if (Times.Fell[Index].Num() == 1 && Times.Faded[Index].Num() == 1)
				{
					Arena.Check(Times.Faded[Index][0] - Times.Fell[Index][0] > 0.25, Name + TEXT(" só vira sombra depois de cair"), FString::Printf(TEXT("%.2f e %.2f"), Times.Fell[Index][0], Times.Faded[Index][0]));
					Report += FString::Printf(TEXT(" | %s sobe %.0f, cai em %.2f, sombra em %.2f"), Classes[Index], Top[Index] - From[Index], Times.Fell[Index][0], Times.Faded[Index][0]);
				}
				// o chefe é pesado demais para sair do chão
				Arena.Check(Row.Enemies[Index]->GetData().Weight < 0.5 || Top[Index] - From[Index] > 10.0, Name + TEXT(" é arremessado"), FString::SanitizeFloat(Top[Index] - From[Index]));
			}
			AddInfo(FString::Printf(TEXT("valores do arremesso a %.0f quadros por segundo%s"), Rate, *Report));
		}
	}
	return true;
}

/** A capa do Senhor da Guerra cai com ele: pousa no corpo ou no chão, sem ficar em pé, afundar nem se rasgar. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindFallCapeTest, "ProjetoMind.Inimigos.CapaCaida", MindGameTestFlags)
bool FMindFallCapeTest::RunTest(const FString&)
{
	int32 Standing = 0;
	int32 Falls = 0;
	for (const bool bStairs : { false, true })
	{
		for (const double Rate : MindTestRates)
		{
			FMindArena Arena(*this, Rate, false);
			Arena.Reset(FVector(0.0, 2500.0, 0.0));
			const TOptional<FStairs> Stairs = bStairs ? TOptional<FStairs>(FStairs(Arena)) : TOptional<FStairs>();
			TArray<AMindEnemy*> Chiefs;
			for (int32 Index = 0; Index < 4; ++Index)
			{
				Chiefs.Add(&UMindHorde::Get(Arena.World()).Spawn(TEXT("ork_chefe"), FVector((Index - 1.5) * 900.0, 0.0, 0.0), FVector(0.0, 1.0, 0.0)));
				Chiefs.Last()->Wait(99.0);
				if (bStairs)
				{
					Chiefs.Last()->PlaceAt(FVector(Chiefs.Last()->GetFeet().X, -340.0, FStairs::High * FStairs::Count), 90.0);
				}
			}
			Arena.Run(bStairs ? 0.4 : 1.5);
			for (int32 Index = 0; Index < Chiefs.Num(); ++Index)
			{
				Kill(*Chiefs[Index], EMindHitKind::Heavy, FRotator(0.0, 90.0 * Index, 0.0).Vector());
			}
			const auto Link = [&](const AMindEnemy& Chief, int32 Strip, int32 Which) { return Chief.GetBone(*FString::Printf(TEXT("capa_%d_%d"), Strip, Which)); };
			// do ponto até a pele ou até o chão, o que estiver mais perto: pano que pousou não fica longe dos dois
			const auto Loose = [&](const AMindEnemy& Chief, const FVector& Point)
			{
				double Near = Point.Z - (bStairs ? FStairs::Floor(Point) : 0.0);
				for (const auto& [From, To] : { TPair<FName, FName>(TEXT("pelvis"), TEXT("spine_03")), TPair<FName, FName>(TEXT("spine_03"), TEXT("head")), TPair<FName, FName>(TEXT("upperarm_l"), TEXT("upperarm_r")), TPair<FName, FName>(TEXT("thigh_l"), TEXT("calf_l")), TPair<FName, FName>(TEXT("thigh_r"), TEXT("calf_r")) })
				{
					Near = FMath::Min(Near, FMath::PointDistToSegment(Point, Chief.GetBone(From), Chief.GetBone(To)) - 25.0);
				}
				return FMath::Max(0.0, Near);
			};
			FStreak Sunk{ 8.0 };
			FStreak Torn{ 2.4 };
			for (int32 Left = FMath::RoundToInt32(1.0 * Rate); Left > 0; --Left)
			{
				Arena.Step();
				double Deepest = 0.0;
				double Stretch = 0.0;
				for (const AMindEnemy* Chief : Chiefs)
				{
					for (int32 Strip = 0; Strip < 3; ++Strip)
					{
						for (int32 Which = 1; Which < 4; ++Which)
						{
							Deepest = FMath::Max(Deepest, bStairs ? FStairs::Inside(Link(*Chief, Strip, Which)) : -Link(*Chief, Strip, Which).Z);
							if (Strip > 0)
							{
								Stretch = FMath::Max(Stretch, FVector::Dist(Link(*Chief, Strip, Which), Link(*Chief, Strip - 1, Which)) / FVector::Dist(Link(*Chief, Strip, 0), Link(*Chief, Strip - 1, 0)));
							}
						}
					}
				}
				Sunk.Add(Deepest, 1.0 / Rate);
				Torn.Add(Stretch, 1.0 / Rate);
			}
			FString Report;
			for (int32 Index = 0; Index < Chiefs.Num(); ++Index)
			{
				double Far = 0.0;
				for (int32 Strip = 0; Strip < 3; ++Strip)
				{
					for (int32 Which = 1; Which < 4; ++Which)
					{
						Far = FMath::Max(Far, Loose(*Chiefs[Index], Link(*Chiefs[Index], Strip, Which)));
					}
				}
				Report += FString::Printf(TEXT(" | golpe a %d°: %.0f"), 90 * Index, Far);
				Standing += Far > 60.0;
				++Falls;
			}
			// a 30 quadros por segundo dois quadros já são 0,07 s
			Arena.Check(Sunk.Longest < FMath::Max(0.05, 2.5 / Rate), TEXT("a capa não atravessa o chão"), FString::Printf(TEXT("%.1f cm, %.2f s"), Sunk.Most, Sunk.Longest));
			Arena.Check(Torn.Longest < 0.05, TEXT("as tiras não se separam"), FString::Printf(TEXT("%.2f vezes, %.2f s"), Torn.Most, Torn.Longest));
			AddInfo(FString::Printf(TEXT("valores da capa %s a %.0f quadros por segundo: afunda %.1f cm, estica %.2f, a ponta mais solta, em cm%s"), bStairs ? TEXT("na escada") : TEXT("no chão"), Rate, Sunk.Most, Torn.Most, *Report));
		}
	}
	// cada queda é uma: em poucas a ponta demora a descer; em muitas, a capa ficou em pé
	TestTrue(FString::Printf(TEXT("a capa pousa: %d de %d quedas com uma ponta no ar depois de um segundo"), Standing, Falls), Standing < 8);
	AddInfo(FString::Printf(TEXT("valores da capa: %d de %d quedas com uma ponta no ar depois de um segundo"), Standing, Falls));
	return true;
}

/** O tempo do especial segura o corpo no meio da queda; quem morre deitado fica deitado; e o corpo usado volta inteiro. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindFallTimeTest, "ProjetoMind.Inimigos.QuedaNoTempo", MindGameTestFlags)
bool FMindFallTimeTest::RunTest(const FString&)
{
	for (const double Rate : { 30.0, 60.0, 144.0 })
	{
		// parado no ar pelo especial
		{
			FMindArena Arena(*this, Rate, false);
			Arena.Reset(FVector(0.0, 2500.0, 0.0));
			FRow Row(Arena);
			const auto Hip = [&](int32 Index) { return Row.Enemies[Index]->GetBone(TEXT("pelvis")); };
			for (AMindEnemy* Enemy : Row.Enemies)
			{
				Kill(*Enemy, EMindHitKind::Heavy, FVector(0.0, -1.0, 0.0), 300.0);
			}
			Arena.Run(0.2);
			TArray<FVector> Before;
			TArray<double> Speed;
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				Before.Add(Hip(Index));
			}
			Arena.Step();
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				Speed.Add(FVector::Dist(Hip(Index), Before[Index]) * Rate);
			}
			UMindStage::Get(Arena.World()).EnemyTime = 0.0;
			Arena.Run(3.0 / Rate);
			TArray<TArray<FVector>> Still;
			for (const AMindEnemy* Enemy : Row.Enemies)
			{
				Still.Add(Pose(*Enemy));
			}
			double Drift = 0.0;
			for (int32 Left = FMath::RoundToInt32(0.7 * Rate); Left > 0; --Left)
			{
				Arena.Step();
				for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
				{
					Drift = FMath::Max(Drift, Farthest(Pose(*Row.Enemies[Index]), Still[Index]));
				}
			}
			Arena.Check(Drift < 0.5, TEXT("com o tempo parado o corpo não se mexe"), FString::SanitizeFloat(Drift));

			UMindStage::Get(Arena.World()).EnemyTime = 1.0;
			Arena.Run(2.0 / Rate);
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				Before[Index] = Hip(Index);
			}
			Arena.Run(2.0 / Rate);
			FString Report;
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				const double After = FVector::Dist(Hip(Index), Before[Index]) * Rate / 2.0;
				Report += FString::Printf(TEXT(" | %s %.0f e %.0f"), Classes[Index], Speed[Index], After);
				Arena.Check(After > Speed[Index] * 0.5, FString(Classes[Index]) + TEXT(" continua a queda de onde parou"), FString::Printf(TEXT("%.0f antes, %.0f depois"), Speed[Index], After));
			}
			Arena.Run(0.6);
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				const double Head = Row.Enemies[Index]->GetBone(TEXT("head")).Z / Row.Enemies[Index]->GetData().Tall;
				Arena.Check(Head < 0.45, FString(Classes[Index]) + TEXT(" termina no chão depois do especial"), FString::SanitizeFloat(Head));
			}
			AddInfo(FString::Printf(TEXT("valores do especial a %.0f quadros por segundo: parado, mexe %.2f cm; velocidade do quadril antes e depois, em cm/s%s"), Rate, Drift, *Report));
		}

		// morre deitado, e depois volta inteiro
		{
			FMindArena Arena(*this, Rate, false);
			Arena.Reset(FVector(0.0, 2500.0, 0.0));
			// os mesmos sorteios na entrada do corpo novo e na do usado
			constexpr int32 Seed = 7;
			constexpr double Settle = 0.4;
			FMath::RandInit(Seed);
			FRow Row(Arena, Settle);
			const auto Entrance = [&]
			{
				TArray<TArray<FVector>> Poses;
				for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
				{
					TArray<FVector>& Local = Poses.Add_GetRef(Pose(*Row.Enemies[Index]));
					for (FVector& Bone : Local)
					{
						Bone = Row.Enemies[Index]->GetActorTransform().InverseTransformPosition(Bone);
					}
				}
				return Poses;
			};
			const TArray<TArray<FVector>> Fresh = Entrance();
			Arena.Run(1.2);

			for (AMindEnemy* Enemy : Row.Enemies)
			{
				Enemy->GetTarget().MaxHp = Enemy->GetTarget().Hp = 9999;
				Enemy->GetTarget().Strike({ 1, EMindHitKind::Starter, 900.0 / FMath::Max(0.1, static_cast<double>(Enemy->GetData().Weight)), Enemy->GetTarget().GetCenter(), FVector(0.0, -1.0, 0.0) });
			}
			TArray<int32> Frames;
			Frames.Init(0, Row.Enemies.Num());
			TArray<double> Lying;
			Lying.Init(-1.0, Row.Enemies.Num());
			TArray<double> Rise;
			Rise.Init(-1000.0, Row.Enemies.Num());
			TArray<double> Drift;
			Drift.Init(0.0, Row.Enemies.Num());
			TArray<FVector> Place;
			Place.Init(FVector::ZeroVector, Row.Enemies.Num());
			for (int32 Left = FMath::RoundToInt32(4.2 * Rate); Left > 0; --Left)
			{
				Arena.Step();
				for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
				{
					AMindEnemy& Enemy = *Row.Enemies[Index];
					const double Head = Enemy.GetBone(TEXT("head")).Z;
					if (Enemy.GetState() == EMindEnemyState::Dead)
					{
						Rise[Index] = FMath::Max(Rise[Index], Head - Lying[Index]);
						Drift[Index] = FMath::Max(Drift[Index], FVector::Dist2D(Enemy.GetBone(TEXT("pelvis")), Place[Index]));
					}
					else if (Enemy.GetState() == EMindEnemyState::Down && ++Frames[Index] > FMath::RoundToInt32(0.25 * Rate))
					{
						Lying[Index] = Head;
						Place[Index] = Enemy.GetBone(TEXT("pelvis"));
						Kill(Enemy, EMindHitKind::Heavy, FVector(0.0, -1.0, 0.0));
					}
				}
			}
			FString Report;
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				Report += FString::Printf(TEXT(" | %s cabeça a %.0f, sobe %.0f, anda %.0f"), Classes[Index], Lying[Index], Rise[Index], Drift[Index]);
				Arena.Check(Lying[Index] >= 0.0, FString(Classes[Index]) + TEXT(" foi derrubado e morto no chão"));
				Arena.Check(Rise[Index] < 25.0, FString(Classes[Index]) + TEXT(" morto no chão, não se levanta"), FString::SanitizeFloat(Rise[Index]));
				Arena.Check(Drift[Index] < 160.0, FString(Classes[Index]) + TEXT(" morto no chão, não sai voando"), FString::SanitizeFloat(Drift[Index]));
				Arena.Check(Row.Enemies[Index]->GetState() == EMindEnemyState::Off, FString(Classes[Index]) + TEXT(" some no fim"));
			}
			UMindHorde::Get(Arena.World()).Stop();
			FMath::RandInit(Seed);
			const FRow Again(Arena, Settle);
			Arena.Check(Again.Enemies == Row.Enemies, TEXT("os corpos são reaproveitados"));
			const TArray<TArray<FVector>> Reused = Entrance();
			double Worst = 0.0;
			for (int32 Index = 0; Index < Row.Enemies.Num(); ++Index)
			{
				Worst = FMath::Max(Worst, Farthest(Fresh[Index], Reused[Index]));
			}
			Arena.Check(Worst < 1.0, TEXT("o corpo usado volta com a mesma pose do novo"), FString::SanitizeFloat(Worst));
			AddInfo(FString::Printf(TEXT("valores de quem morre deitado a %.0f quadros por segundo: ao voltar, a pose difere %.2f cm%s"), Rate, Worst, *Report));
		}
	}
	return true;
}

#endif
