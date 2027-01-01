#pragma once

#include "Camera/PlayerCameraManager.h"
#include "Data/MindTypes.h"
#include "MindCameraManager.generated.h"

class AMindHero;
class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class USpotLightComponent;

/**
 * Câmera de terceira pessoa sobre o ombro (scripts/player/camera_rig.gd): distância e altura por postura, colisão por esfera,
 * tremor por trauma, mergulho na aterrissagem e campo de visão que abre com a velocidade. No especial ela sobe, se afasta e gira;
 * e a imagem inteira passa pelo material da tela quando há golpe, esquiva ou especial (Core/MindStage.h).
 * O tremor usa tempo real, para não congelar junto com a pausa de impacto.
 */
UCLASS()
class PROJETOMINDUE_API AMindCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	AMindCameraManager();

	/** Tremor: de 0 a 1. Os pequenos não se somam. */
	void AddTrauma(double Amount);
	/** Abre (positivo) ou fecha o campo de visão por um instante, em graus. */
	void KickFov(double Degrees);
	/** Empurra a câmera para baixo, em cm/s: pousos e passadas fortes. */
	void Dip(double Speed) { DipSpeed -= Speed; }
	/** Vai direto para o lugar certo, sem transição. */
	void Snap();
	/** Passa a outro enquadramento, deslizando do atual por estes segundos. */
	void SetMode(EMindCameraMode Next, double Time = 0.55);
	EMindCameraMode GetMode() const { return Mode; }
	/** De que lado do herói a vitrine o olha, em graus. */
	double GetShowcaseYaw() const { return ShowcaseYaw; }

	double GetTrauma() const { return Trauma; }

	UPROPERTY(EditAnywhere, Category = "Mind|Câmera", meta = (Units = "cm"))
	float Distance = 520.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Câmera", meta = (Units = "cm"))
	float CrouchDistance = 410.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Câmera", meta = (Units = "cm"))
	float AimDistance = 430.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Câmera", meta = (Units = "cm"))
	float Shoulder = 55.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Câmera", meta = (Units = "cm"))
	float StandHeight = 172.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Câmera", meta = (Units = "cm"))
	float CrouchHeight = 115.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Câmera")
	float FollowResponse = 16.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Câmera")
	float VerticalResponse = 11.0f;
	/** Trauma perdido por segundo. */
	UPROPERTY(EditAnywhere, Category = "Mind|Câmera")
	float ShakeDecay = 1.4f;

protected:
	virtual void UpdateViewTargetInternal(FTViewTarget& OutVT, float DeltaTime) override;

private:
	void Follow(const AMindHero& Hero, double Delta, FMinimalViewInfo& View);
	void FrameMenu(const AMindHero& Hero, FMinimalViewInfo& View) const;
	void FrameShowcase(const AMindHero& Hero, FMinimalViewInfo& View) const;
	/** O lado mais livre para ver o herói de frente: nem parede, nem boneco na frente da roupa. */
	double FindShowcaseYaw(const AMindHero& Hero) const;
	void Shake(double Real, FMinimalViewInfo& View);
	void UpdateFov(const AMindHero& Hero, double Real, FMinimalViewInfo& View);
	void UpdateLights(const AMindHero& Hero, double Real);
	/** Só entra na imagem quando tem o que mostrar: assim não custa nada no resto do tempo. */
	void UpdateScreen(FMinimalViewInfo& View);
	/** Fração livre do caminho de uma esfera entre dois pontos. */
	double Sweep(const FVector& From, const FVector& To) const;

	/** Luzes que só tocam os personagens: recortam a silhueta na noite, sem clarear a praça. */
	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<USpotLightComponent> Key;
	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<USpotLightComponent> Rim;
	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UDirectionalLightComponent> Fill;
	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UDirectionalLightComponent> Back;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Screen;

	EMindCameraMode Mode = EMindCameraMode::Follow;
	double ShowcaseYaw = 0.0;
	double MenuTime = 0.0;
	/** De onde a transição partiu, e quanto dela já foi, de 0 a 1. */
	FTransform Origin;
	double Blend = 1.0;
	double BlendTime = 1.0;
	/** Energia das luzes de perto, e quanto das que alcançam todos. */
	double KeyEnergy = 0.0;
	double RimEnergy = 0.0;
	double FarShare = 1.0;

	bool bSnap = true;
	FVector Pivot = FVector::ZeroVector;
	FVector LastFeet = FVector::ZeroVector;
	double Arm = 0.0;
	double Height = 0.0;
	double DipOffset = 0.0;
	double DipSpeed = 0.0;
	double Trauma = 0.0;
	double ShakeTime = 0.0;
	double SwayTime = 0.0;
	/** Vertical, em graus. */
	double Fov = 0.0;
	double FovKick = 0.0;
	/** Deslocamento para o lado do ombro, que cresce um pouco ao atirar. */
	double Side = 0.0;
};
