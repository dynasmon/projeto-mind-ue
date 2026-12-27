#pragma once

#include "Fx/MindRequiemView.h"
#include "Fx/MindSpellView.h"
#include "Subsystems/WorldSubsystem.h"
#include "MindPresentation.generated.h"

class AMindCameraManager;
class AMindDummy;
class AMindEnemy;
class AMindHero;
class UMindAudio;
class UMindFx;
struct FMindAim;
struct FMindAttack;
struct FMindHit;
struct FMindHurt;

/**
 * Responde aos avisos das regras com som, efeitos, tremor de câmera e pausa de impacto (scripts/core/presentation.gd).
 * É o único ponto de ligação: herói, combate e inimigos não sabem que esta classe existe.
 */
UCLASS()
class PROJETOMINDUE_API UMindPresentation : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Começa a acompanhar cada um. Chamado por quem monta a partida. */
	void Follow(AMindHero& InHero);
	void Follow(AMindDummy& Dummy);
	void Follow(AMindEnemy& Enemy);
	/** Chuva, tochas e trovões. */
	void StartAmbience();

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void FollowMovement();
	void FollowCombat();
	void FollowSpecial();
	void FollowLife();

	void HandleStep(const FVector& At);
	void HandleLanding(double Impact);
	void HandleSwing(const FMindAttack& Attack);
	void HandleSwingImpact(const FMindAttack& Attack);
	void HandleHit(const FMindHit& Hit);
	void HandleShot(int32 Side, const FVector& Muzzle, const FMindAim& Aim);
	void HandleHurt(const FMindHurt& Hurt);
	/** Pé, corpo ou lâmina na água: respingo e ondas nas poças. */
	void Wet(const FVector& At, double Strength);
	/** A chuva bate na cabeça e nos ombros do herói. */
	void WetHero();
	/** A lâmina que raspa na pedra solta faíscas. */
	void ScrapeStone();

	UMindFx& Fx() const;
	UMindAudio& Audio() const;
	AMindCameraManager* Camera() const;
	/** Tremor e soco no campo de visão, se houver câmera. */
	void Shake(double Trauma, double FovKick = 0.0) const;
	/** Daqui a tantos segundos do jogo, se este mundo ainda existir. */
	void Later(double Seconds, TFunction<void()> Do);

	UPROPERTY(Transient)
	TObjectPtr<AMindHero> Hero;

	FMindSpellView Spells;
	FMindRequiemView Requiem;

	/** Ponta da lâmina no quadro anterior. */
	FVector LastTip = FVector::ZeroVector;
	bool bBladeWasOut = false;
	double NextScrape = 0.0;
};
