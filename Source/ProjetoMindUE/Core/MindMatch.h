#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindMatch.generated.h"

class AMindHero;

enum class EMindScene : uint8
{
	/** A primeira tela: a praça vazia, com o herói diante da catedral. */
	Menu,
	/** A praça com os bonecos. */
	Practice,
	Fight,
	Result
};

/**
 * O caminho de uma partida: primeira tela, treino, luta e resultado (scripts/main.gd). As telas ficam por conta de AMindHud.
 * Quem começa ou recomeça passa por aqui: nada da partida anterior segue para a próxima.
 */
UCLASS()
class PROJETOMINDUE_API UMindMatch : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMindMatch& Get(const UWorld& World) { return *World.GetSubsystem<UMindMatch>(); }

	/** O herói já está onde as partidas começam. Chamado uma vez, por quem monta o nível. */
	void Setup(AMindHero& InHero);

	/** Volta à primeira tela. */
	void Menu();
	/** Volta para a praça com os bonecos. */
	void Practice();
	/** Começa ou recomeça as hordas nesta dificuldade, de 0 a 3. */
	void Fight(int32 Level, int32 Seed = 0);
	/** O mesmo portão, do começo. */
	void FightAgain();

	EMindScene GetScene() const { return Scene; }
	bool HasWon() const { return bWon; }
	/** A última dificuldade lutada, ou a guardada nas opções. */
	int32 Level = 1;
	/** Nota da última partida, de 1 (D) a 7 (SSS). */
	int32 GetGrade() const;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnScene, EMindScene);
	/** Mudou de cena, ou recomeçou a mesma. */
	FOnScene OnScene;

private:
	void Go(EMindScene Next);
	/** O herói de volta ao começo, inteiro, com tudo zerado e nada no ar. Da primeira tela, a câmera desliza até as costas dele. */
	void Reset();
	void HandleOver(bool bVictory);
	void HandleHeroDied();
	/** Chama daqui a tantos segundos, se até lá ninguém começou outra coisa. */
	void Later(double Seconds, TFunction<void()> Do);

	UPROPERTY(Transient)
	TObjectPtr<AMindHero> Hero;

	EMindScene Scene = EMindScene::Practice;
	bool bWon = false;
	FVector Start = FVector::ZeroVector;
	double StartYaw = 0.0;
	/** Muda a cada começo: um aviso atrasado da partida anterior não vale mais. */
	int32 Run = 0;
};
