#pragma once

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/MindCombat.h"
#include "Tests/AutomationCommon.h"

class AMindDummy;
class AMindHero;

inline constexpr EAutomationTestFlags MindGameTestFlags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

/** As taxas de quadros em que cada regra tem de dar o mesmo resultado. */
inline constexpr double MindTestRates[] = { 30.0, 60.0, 144.0, 240.0 };

/**
 * Um mundo só para testar o jogo: chão, uma parede em que dá para se agarrar e o herói.
 * Anda no passo de tempo pedido, sem esperar o relógio. Chão em Z = 0; a parede fica em X = `WallX`.
 */
class FMindArena
{
public:
	static constexpr double WallX = 1000.0;

	/** `bWall`: as hordas usam o lugar dos portões da praça, que cai dentro da parede. */
	FMindArena(FAutomationTestBase& InTest, double InRate, bool bWall = true);
	~FMindArena();

	/** Um quadro. */
	void Step();
	/** Quadros até passar este tempo. */
	void Run(double Seconds);
	/** Quadros até a condição valer. Falso se o tempo acabar antes. */
	bool RunUntil(TFunctionRef<bool()> Done, double MaxSeconds);

	/** Põe o herói inteiro e parado num ponto, olhando para `Yaw`, e solta todos os botões. */
	void Reset(const FVector& Feet = FVector::ZeroVector, double Yaw = -90.0);
	/** Segura a direção: X à frente da câmera, Y à direita. */
	void Hold(double Forward, double Right = 0.0);
	AMindDummy& AddDummy(const FVector& Feet, int32 Hp = 250);
	/** Caixa do cenário: centro da base, tamanho e perfil de colisão. */
	void AddBox(const FVector& Base, const FVector& Size, FName Profile);

	void Check(bool bValue, const FString& What, const FString& Detail = FString());
	void Near(double Actual, double Expected, double Tolerance, const FString& What);

	UWorld& World() const { return *Wrapper.GetTestWorld(); }

	AMindHero* Hero = nullptr;
	/** Acertos desde o último `Reset`. */
	TArray<FMindHit> Hits;
	double Rate;

private:
	FAutomationTestBase& Test;
	FTestWorldWrapper Wrapper;
};

#endif
