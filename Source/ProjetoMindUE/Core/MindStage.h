#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindStage.generated.h"

/**
 * O que a luta faz com a cena inteira: congela os inimigos, tira a cor, afasta a câmera e marca a tela
 * (scripts/core/game.gd e o screen_fx da interface). A câmera e o tempo dos inimigos leem daqui.
 */
UCLASS()
class PROJETOMINDUE_API UMindStage : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMindStage& Get(const UWorld& World) { return *World.GetSubsystem<UMindStage>(); }

	/** Um golpe pesado tinge as bordas da tela. */
	void Punch(double Force, const FLinearColor& Color);
	/** Linhas de velocidade da esquiva. */
	void Rush() { Speed = 1.0; }
	/** A tela trinca e cai em cacos. */
	void Break(double Strength = 1.0) { Shatter = Strength; }
	/** Nada da partida anterior passa adiante. */
	void Reset();

	/** 0 congela os inimigos e tudo o que eles lançaram. */
	double EnemyTime = 1.0;
	/** De 0 a 1: preto e branco, só o sangue tem cor. */
	double Noir = 0.0;
	/** De 0 a 1: a câmera sobe, se afasta e gira devagar. */
	double Cine = 0.0;
	/** De 0 a 1: o céu e a lua se apagam. */
	double Dusk = 0.0;

	/** Golpe, esquiva, preto e branco e trinca, na ordem do material da tela. Com os efeitos de tela desligados nas opções, só o preto e branco. */
	FVector4 GetScreen() const;
	const FLinearColor& GetHitColor() const { return HitColor; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	double Hit = 0.0;
	double Speed = 0.0;
	double Shatter = 0.0;
	FLinearColor HitColor = FLinearColor::White;
};
