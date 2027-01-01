#pragma once

#include "Fx/MindMageView.h"
#include "Fx/MindEclipseView.h"
#include "Fx/MindRequiemView.h"
#include "Fx/MindSpellView.h"
#include "Subsystems/WorldSubsystem.h"
#include "MindPresentation.generated.h"

class AMindCameraManager;
class AMindDummy;
class AMindEnemy;
class AMindHero;
class AMindPortal;
class UAudioComponent;
class UMindAudio;
class UMindFx;
class UMindHorde;
struct FMindAim;
struct FMindAttack;
struct FMindEnemyAttack;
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
	/** As hordas, e com elas cada inimigo, cada portão e os feitiços. */
	void Follow(UMindHorde& Horde);
	/** Chuva, tochas e trovões. */
	void StartAmbience();

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void FollowMovement();
	void FollowCombat();
	void FollowSpecial();
	void FollowLife();
	void Follow(AMindEnemy& Enemy);
	void Follow(AMindPortal& Portal);
	void FollowHexes();

	void HandleStep(const FVector& At);
	void HandleLanding(double Impact);
	void HandleSwing(const FMindAttack& Attack);
	void HandleSwingImpact(const FMindAttack& Attack);
	void HandleSpell(EMindSpellBeat Beat, const FMindAttack& Attack, const FVector& From, const FVector& To);
	void HandleHit(const FMindHit& Hit);
	void HandleShot(int32 Side, const FVector& Muzzle, const FMindAim& Aim);
	void HandleHurt(const FMindHurt& Hurt);
	void HandleWarned(AMindEnemy& From, const FMindEnemyAttack& Attack);
	void HandleStruck(AMindEnemy& From, const FMindEnemyAttack& Attack, const FVector& At);
	void HandleHeavyStep(AMindEnemy& From);
	/** O zumbido dos portões abertos. */
	void Hum();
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
	/** Treme o controle nas mãos do jogador: motor fraco, motor forte e segundos. */
	void Rumble(double Weak, double Strong, double Seconds) const;
	/** Daqui a tantos segundos do jogo, se este mundo ainda existir. */
	void Later(double Seconds, TFunction<void()> Do);

	UPROPERTY(Transient)
	TObjectPtr<AMindHero> Hero;

	/** Na ordem dos portões da horda; vazio enquanto não abriram. */
	TArray<TWeakObjectPtr<UAudioComponent>> Hums;

	/** Os feitiços do xamã, as magias do Mago e os especiais. */
	FMindSpellView Spells;
	FMindMageView Magic;
	FMindRequiemView Requiem;
	FMindEclipseView Eclipse;

	/** Ponta da lâmina no quadro anterior. */
	FVector LastTip = FVector::ZeroVector;
	bool bBladeWasOut = false;
	double NextScrape = 0.0;
};
