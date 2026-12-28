#pragma once

#include "InputCoreTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "MindMonkey.generated.h"

class AMindHero;
class AMindHud;

/**
 * Joga ao acaso para achar o que os testes dirigidos não pegam (tools/monkey.gd): teclas e botões quaisquer, trocas de espada, telas,
 * recomeços e treino no meio de golpes e especiais. A cada quadro confere se o jogo continua são.
 * Só existe com `-MindAcaso=semente:segundos` na linha de comando. A mesma semente repete a mesma partida.
 */
UCLASS()
class UMindMonkey : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override;

private:
	AMindHero& GetHero() const;
	AMindHud& GetHud() const;
	void Tap(const FKey& Key);
	/** Mãos no teclado, no mouse e no controle. */
	void Mash();
	/** O que muda a partida inteira. */
	void ShakeUp();
	/** Anda pelas telas sem nunca escolher sair do jogo. */
	void Browse();
	void Release();

	/** O que nunca pode acontecer, faça o jogador o que fizer. */
	void Inspect(double Delta);
	/** Falha se durar mais que tantos segundos. */
	void Watch(const TCHAR* What, bool bWrong, double Allowed, double Delta);
	/** `Detail` muda de uma vez para outra; `What` é o que conta como a mesma falha. */
	void Fail(const TCHAR* What, const FString& Detail = FString());
	void Note(const FString& What);
	void Finish();

	/** Sozinho no treino e sem mexer em nada, até tudo o que se apaga por conta própria se apagar. */
	static constexpr double Rest = 6.0;

	FRandomStream Random;
	int32 Seed = 1;
	double Limit = 120.0;
	double Clock = 0.0;
	/** Quando parou de jogar. Zero: ainda joga. */
	double Stopped = 0.0;
	double NextShake = 4.0;
	/** Quantas vezes cada falha aconteceu. */
	TMap<FName, int32> Failures;
	int32 FirstActors = 0;
	TArray<FKey> Held;
	/** As últimas coisas feitas, para explicar uma falha. */
	TArray<FString> Recent;
	TMap<FName, double> Watches;
	/** Por quantas partidas, telas e especiais passou. */
	int32 Fights = 0;
	int32 Screens = 0;
	int32 Specials = 0;
	/** Quadros com a vez de atacar, somados os de todos os inimigos. */
	int64 Turns = 0;
	bool bWasOpen = false;
};
