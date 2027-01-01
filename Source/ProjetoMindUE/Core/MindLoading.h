#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindLoading.generated.h"

class AMindHero;

/**
 * Abre a partida com a tela coberta (scripts/main.gd, _warm_up). Atrás dela a placa de vídeo prepara os shaders, as texturas chegam
 * e cada efeito e inimigo é desenhado uma vez: nem o primeiro golpe nem a primeira luta engasgam.
 */
UCLASS()
class PROJETOMINDUE_API UMindLoading : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Cobre a tela. Chamado por quem monta a partida, com o herói já no lugar. */
	void Begin();

	/** Verdadeiro também num mundo que nunca começou a carregar, como o dos testes. */
	bool IsOver() const { return Stage == EStage::Over; }
	/** 1 com a tela coberta, 0 com o jogo à vista. */
	double GetCover() const { return Cover; }
	/** De 0 a 1. */
	double GetProgress() const { return Shown; }
	/** Atrás da cobertura, tudo está sendo desenhado uma vez: a hora de a interface ensaiar as telas dela. */
	bool IsShowing() const { return Stage == EStage::Show; }
	/** Os shaders estão demorando: é a primeira vez neste computador, ou o driver de vídeo mudou. */
	bool IsFirstTime() const;

	/** A cortina abre na primeira tela, e não no treino. Nos ensaios e nos robôs é o treino. */
	bool bToMenu = false;

	/** A praça está à vista: na primeira tela ou com o jogador no comando do herói. */
	FSimpleMulticastDelegate OnOver;

	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return Cover > 0.0; }
	virtual TStatId GetStatId() const override;

private:
	enum class EStage : uint8
	{
		/** Espera a fila de shaders, com a praça desligada para sobrar processador. */
		Shaders,
		/** A câmera dá uma volta com todos os efeitos e os inimigos à mostra. */
		Show,
		/** A luz e as texturas assentam na vista em que o jogo começa. */
		Settle,
		Over
	};

	void Go(EStage Next);
	/** Vira a câmera e põe tudo diante dela. */
	void Look(double Yaw);
	void DrawWorld(bool bDraw) const;

	UPROPERTY(Transient)
	TObjectPtr<AMindHero> Hero;

	EStage Stage = EStage::Over;
	/** Segundos e quadros na etapa atual. */
	double Clock = 0.0;
	int32 Frames = 0;
	/** Quadros seguidos com a fila vazia. */
	int32 Quiet = 0;
	/** O maior tamanho que a fila de shaders já teve. */
	int32 Most = 1;
	double Goal = 0.0;
	double Shown = 0.0;
	double Cover = 0.0;
	FRotator View = FRotator::ZeroRotator;
};
