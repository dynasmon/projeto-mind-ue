#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/MindCameraManager.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"
#include "Player/MindPlayerController.h"

namespace
{
	/** Põe um jogador de verdade no comando do herói e devolve a câmera dele. */
	AMindCameraManager& Possess(FMindArena& Arena)
	{
		AMindPlayerController* Player = Arena.World().SpawnActor<AMindPlayerController>();
		Player->Possess(Arena.Hero);
		Player->SetViewTarget(Arena.Hero);
		return *CastChecked<AMindCameraManager>(Player->PlayerCameraManager);
	}
}

/** Distância, atraso ao correr, parede atrás, campo de visão e tremor: iguais a 30 e a 240 quadros por segundo. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindCameraTest, "ProjetoMind.Camera.Seguir", MindGameTestFlags)
bool FMindCameraTest::RunTest(const FString&)
{
	TArray<FVector> Behind;
	TArray<double> Dips;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		AMindCameraManager& Camera = Possess(Arena);
		const auto Offset = [&] { return Camera.GetCameraLocation() - Hero.GetFeet(); };

		Arena.Reset(FVector(0.0, 1500.0, 0.0));
		Hero.View.Pitch = -7.0;
		Camera.Snap();
		Arena.Run(1.0);
		// 5,2 m atrás do ombro, que fica 1,72 m acima do chão e 0,55 m para a direita. Olhando para -Y, a direita é +X
		const double Pitch = FMath::DegreesToRadians(7.0);
		Arena.Near(FVector::Dist(Offset(), FVector(55.0, 520.0 * FMath::Cos(Pitch), 172.0 + 520.0 * FMath::Sin(Pitch))), 0.0, 2.0, TEXT("lugar da câmera parada"));
		Arena.Check(FVector::DotProduct(Camera.GetCameraRotation().Vector(), FVector(0.0, -1.0, 0.0)) > 0.98, TEXT("olha para onde o herói olha"), Camera.GetCameraRotation().ToString());
		const double Wanted = MindData::Rules().Settings.Defaults.VideoFov;
		const double Seen = FMath::RadiansToDegrees(2.0 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Camera.GetFOVAngle()) / 2.0) / Camera.GetCameraCacheView().AspectRatio));
		Arena.Near(Seen, Wanted, 0.1, TEXT("campo de visão vertical"));

		// correndo, a câmera fica para trás sempre a mesma distância
		Hero.Movement().bWishRun = true;
		Arena.Hold(1.0);
		Arena.Run(1.5);
		Behind.Add(Offset());
		Arena.Hold(0.0);
		Arena.Run(0.5);

		// aterrissar abaixa a câmera e ela volta
		Arena.Run(1.0);
		const double Rest = Offset().Z;
		Camera.Dip(300.0);
		double Lowest = Rest;
		for (int32 Left = FMath::RoundToInt32(0.5 * Rate); Left > 0; --Left)
		{
			Arena.Step();
			Lowest = FMath::Min(Lowest, Offset().Z);
		}
		Dips.Add(Rest - Lowest);
		Arena.Run(0.7);
		Arena.Near(Offset().Z, Rest, 0.7, TEXT("a câmera volta depois de aterrissar"));

		// tremor: os pequenos não se somam, os grandes sim, e tudo passa
		Camera.AddTrauma(0.05);
		Camera.AddTrauma(0.05);
		Arena.Near(Camera.GetTrauma(), 0.05, 1e-6, TEXT("tremores pequenos não se somam"));
		Camera.AddTrauma(0.4);
		Camera.AddTrauma(0.4);
		Arena.Near(Camera.GetTrauma(), 0.6125, 1e-6, TEXT("tremores grandes se somam pela metade"));
		Arena.Run(0.2);
		Arena.Near(Camera.GetTrauma(), 0.6125 - 1.4 * 0.2, 0.01, TEXT("o tremor perde 1,4 por segundo"));

		// de costas para a parede, a câmera não entra nela
		Arena.Reset(FVector(FMindArena::WallX - 60.0, 0.0, 0.0), 180.0);
		Camera.Snap();
		Arena.Run(0.5);
		Arena.Check(Camera.GetCameraLocation().X < FMindArena::WallX - 15.0, TEXT("a câmera não atravessa a parede"), Camera.GetCameraLocation().ToString());
	}
	for (const FVector& Place : Behind)
	{
		TestTrue(FString::Printf(TEXT("correndo, a câmera fica no mesmo lugar em todas as taxas: %s e %s"), *Place.ToString(), *Behind[0].ToString()), FVector::Dist(Place, Behind[0]) < 3.0);
	}
	TestTrue(FString::Printf(TEXT("o mergulho da câmera não muda com a taxa: %.1f a %.1f cm"), FMath::Min(Dips), FMath::Max(Dips)), FMath::Max(Dips) - FMath::Min(Dips) < 1.0);
	return true;
}

#endif
