#include "Data/MindUnits.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags MindTestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;
}

/** Valores copiados de `dados/praca.json`, que traz cada objeto nos dois sistemas. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindUnitsPlazaTest, "ProjetoMind.Dados.Unidades.Praca", MindTestFlags)
bool FMindUnitsPlazaTest::RunTest(const FString&)
{
	// Cenario/PortaLateral2: peça espelhada, com as três escalas diferentes
	TestEqual(TEXT("posição da porta"), MindUnits::Position(FVector(-10.16, 0.78, -23.6)), FVector(-1016.0, -2360.0, 78.0), 0.01f);
	TestEqual(TEXT("escala espelhada da porta"), MindUnits::Scale(FVector(-0.84, -0.92, -0.90)), FVector(-0.84, -0.90, -0.92), 1e-9f);

	// Cenario/Estatua2: girada fora dos eixos
	const FQuat Statue = MindUnits::Rotation(FQuat(0.992546141147614, 0.0, 0.12186935544014, 0.0));
	TestTrue(TEXT("rotação da estátua"), Statue.Equals(FQuat(-0.992546141147614, -0.12186935544014, 0.0, 0.0), 1e-9));

	// Aderecos/Refletor/LuzBeco: a luz aponta para -X nos dois sistemas
	const FVector Light = MindUnits::LookRotation(FQuat(0.0, 0.70710676908493, 0.0, 0.70710676908493)).Vector();
	TestEqual(TEXT("direção do refletor"), Light, FVector(-1.0, 0.0, 0.0), 1e-4f);
	return true;
}

/** O jogador nasce olhando para a catedral, em -Y, e a guinada cresce para o lado certo. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindUnitsYawTest, "ProjetoMind.Dados.Unidades.Guinada", MindTestFlags)
bool FMindUnitsYawTest::RunTest(const FString&)
{
	TestEqual(TEXT("frente inicial"), MindUnits::Yaw(0.0), -90.0, 1e-6);
	for (double Radians = -3.1; Radians < 3.1; Radians += 0.1)
	{
		const FVector Expected = MindUnits::Direction(FVector(-FMath::Sin(Radians), 0.0, -FMath::Cos(Radians)));
		const FVector Actual = FRotator(0.0, MindUnits::Yaw(Radians), 0.0).Vector();
		TestEqual(*FString::Printf(TEXT("frente com guinada %.1f"), Radians), Actual, Expected, 1e-6f);
	}
	return true;
}

/** Transformar na Godot e converter tem de dar o mesmo que converter e transformar na Unreal, inclusive em peças espelhadas. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindUnitsTransformTest, "ProjetoMind.Dados.Unidades.Transformacao", MindTestFlags)
bool FMindUnitsTransformTest::RunTest(const FString&)
{
	FRandomStream Random(1234);
	for (int32 Index = 0; Index < 500; ++Index)
	{
		const FQuat Rotation(Random.VRand(), Random.FRandRange(-UE_DOUBLE_PI, UE_DOUBLE_PI));
		const FVector Scale(Random.FRandRange(-2.0, 2.0), Random.FRandRange(-2.0, 2.0), Random.FRandRange(-2.0, 2.0));
		const FVector Origin = Random.VRand() * Random.FRandRange(0.0, 40.0);
		const FVector Point = Random.VRand() * Random.FRandRange(0.1, 20.0);

		const FVector Expected = MindUnits::Position(Origin + Rotation.RotateVector(Scale * Point));
		const FTransform Converted(MindUnits::Rotation(Rotation), MindUnits::Position(Origin), MindUnits::Scale(Scale));
		const FVector Actual = Converted.TransformPosition(MindUnits::Position(Point));
		if (!Actual.Equals(Expected, 1e-6))
		{
			AddError(FString::Printf(TEXT("transformação %d: %s, esperado %s"), Index, *Actual.ToString(), *Expected.ToString()));
			return false;
		}
	}
	return true;
}

#endif
