#pragma once

#include "GameFramework/HUD.h"
#include "UI/MindMenu.h"
#include "UObject/StrongObjectPtr.h"
#include "MindHud.generated.h"

class AMindCameraManager;
class AMindHero;
class AMindPlayerController;
class FMindDeck;
class FMindLessonBoard;
class FMindMenuView;
class FMindOverlay;
class FMindPainter;
class SMindScreen;
class UMaterialInstanceDynamic;
class UMindLoading;
class UMindWeaponData;
enum class EMindScene : uint8;

/**
 * Dona da interface: decide que tela aparece e cumpre o que se escolhe nelas (scripts/ui/game_ui.gd e main.gd).
 * Tudo é desenhado numa folha do Slate, na resolução da janela.
 */
UCLASS()
class PROJETOMINDUE_API AMindHud : public AHUD
{
	GENERATED_BODY()

public:
	AMindHud();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaTime) override;

	/** Esc ou START: para a luta, ou volta uma tela. */
	void PressPause();
	/** Tab ou BACK: abre o arsenal, ou o fecha. */
	void PressArsenal();
	/** Para a luta se nenhuma tela estiver aberta. */
	void Pause();
	/** A tecla que a linha de opções esperava. */
	void Hear(const FKey& Key);
	void ToggleFootIk();
	/** Um aviso curto, embaixo no meio. */
	void Toast(const FString& Text);

	const FMindMenu& GetMenu() const { return Menu; }
	FMindMenu& GetMenu() { return Menu; }

	/** Os painéis da luta. */
	bool bShowPanels = true;

private:
	AMindHero* GetHero() const;
	AMindPlayerController& GetPlayer() const;
	AMindCameraManager& GetCamera() const;
	bool IsReady() const;
	void HandleScene(EMindScene Scene);
	/** O jogador trocou de arma: fica guardada e, fora das telas, o nome dela aparece. */
	void HandleEquipped(const UMindWeaponData& Weapon);
	void Choose(EMindChoice Choice, int32 Value);
	/** Solta o mouse e, se pedido, para o mundo. */
	void Hold(bool bStopWorld);
	/** Fecha tudo e devolve a luta. */
	void Release();
	/** Escurece a tela, faz a troca e volta. */
	void Cover(TFunction<void()> Do);
	/** Começa uma partida: da primeira tela, sem corte, com a câmera deslizando até o herói; das outras, atrás da cortina. */
	void Start(TFunction<void()> Do);
	void OpenArsenal();
	void CloseArsenal();

	void AdvanceCurtain(double Real);
	void AdvanceArsenal(double Real);
	void CountFrames(double Real);
	void Draw(FMindPainter& Painter);
	/** Por baixo da tela de carregamento, uma tela do jogo por quadro: letras, figuras, desfoque e materiais ficam prontos para a primeira vez. */
	void Rehearse(FMindPainter& Painter);
	void DrawLoading(FMindPainter& Painter, const UMindLoading& Loading) const;

	TSharedPtr<SMindScreen> Screen;
	TSharedPtr<FMindDeck> Deck;
	TSharedPtr<FMindLessonBoard> Board;
	TSharedPtr<FMindOverlay> Overlay;
	TSharedPtr<FMindMenuView> View;
	FMindMenu Menu;
	TStrongObjectPtr<UMaterialInstanceDynamic> Rosace;

	/** O que a cortina faz quando a tela está toda preta, e há quanto tempo ela começou a fechar. */
	TFunction<void()> UnderCurtain;
	double CurtainAge = 0.0;
	double Curtain = 0.0;
	/** Segundos em que a tela aberta ainda não escuta: quem apertava botões na luta não confirma nada sem ver. */
	double Deaf = 0.0;
	/** Segundos que a primeira tela ainda leva para se apagar, com a luta já correndo por trás dela. */
	double Leaving = 0.0;
	/** Segundos desde que a partida começou a partir da primeira tela: os painéis esperam a câmera chegar. */
	double PanelAge = 60.0;
	/** Quadros até o herói voltar a obedecer, depois do arsenal. */
	int32 GiveBack = 0;
	FString ToastText;
	double ToastAge = 60.0;

	int32 Rehearsed = 0;
	int32 Tip = 0;
	/** Quadros do último meio segundo, e o mais lento deles. */
	double FpsTime = 0.0;
	int32 FpsFrames = 0;
	double Fps = 60.0;
	double Slowest = 0.0;
	double SlowestShown = 0.0;
};
