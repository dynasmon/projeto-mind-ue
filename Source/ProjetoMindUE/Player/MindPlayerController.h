#pragma once

#include "GameFramework/PlayerController.h"
#include "MindPlayerController.generated.h"

class AMindHero;
class AMindHud;
class FMindMenu;
class UInputAction;
struct FInputActionValue;

/** Leva teclado, mouse e controle aos pedidos do herói e às telas. Os mapeamentos vêm de `Dados/controles.json`, com as trocas do jogador. */
UCLASS()
class PROJETOMINDUE_API AMindPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AMindPlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual bool InputKey(const FInputKeyEventArgs& Event) override;

	AMindHero* GetHero() const;
	/** O último aparelho usado foi um controle: a interface mostra os botões dele. */
	bool IsPad() const { return bPad; }

	/** O mouse sai da câmera e passa a apontar as opções. */
	void SetMenuMode(bool bOn);
	/** Leva setas, controle e mouse às telas, inclusive com o mundo parado. */
	void Steer(FMindMenu& Menu, double Real);
	/** Quanto o jogador virou o herói no arsenal neste quadro, em graus: arrasta com o mouse ou usa o direcional direito. */
	double TakeSpin();
	/** No arsenal o mundo para, mas a câmera continua andando. */
	void RunInPause(bool bOn) { bShouldPerformFullTickWhenPaused = bOn; }
	bool RunsInPause() const { return bShouldPerformFullTickWhenPaused; }

	/** Treme o controle, se for ele que está em uso e a opção deixar. Os motores vão de 0 a 1: o fraco é o agudo, o forte o grave. */
	void Rumble(double Weak, double Strong, double Seconds);

private:
	bool IsHeld(const UInputAction* Action) const;
	void Look(AMindHero& Hero, double Real);
	void Move(AMindHero& Hero);
	void SteerSpin(const FVector2D& Moved, double Real);
	/** Perder o foco pausa a partida: o mouse não fica preso e ninguém apanha sem ver. */
	void HandleFocus(bool bActive);
	AMindHud& Hud() const;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UInputAction>> Actions;

	bool bPad = false;
	/** A direção que as telas estão recebendo, e o tempo até ela se repetir. */
	FIntPoint MenuWay = FIntPoint::ZeroValue;
	double MenuRepeat = 0.0;
	/** Parado, o mouse não tira a marca de onde as setas a puseram. Em pixels. */
	FVector2D MouseAt = FVector2D::ZeroVector;
	/** O botão prendeu o herói do arsenal, e não uma opção. */
	bool bSpinning = false;
	double Spin = 0.0;
	/** Graus por segundo que restam depois de soltar. */
	double SpinSpeed = 0.0;
	FDelegateHandle Focus;
};
