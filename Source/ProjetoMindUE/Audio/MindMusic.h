#pragma once

#include "Audio/MindConductor.h"
#include "Subsystems/WorldSubsystem.h"
#include "MindMusic.generated.h"

class AMindHero;
class UAudioComponent;
class USoundMix;
enum class EMindScene : uint8;
struct FMetaSoundOutput;

/** Uma música entrando ou saindo. Volumes em dB. */
USTRUCT()
struct FMindMusicVoice
{
	GENERATED_BODY()

	/** Vazio sem aparelho de som. */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Sound;

	double From = 0.0;
	double To = 0.0;
	double Volume = 0.0;
	double Age = 0.0;
	double Length = 0.0;
	bool bLeaving = false;
};

/**
 * As músicas (scripts/core/sfx.gd): a da primeira tela e a da luta, uma cedendo à outra. Na luta, a classificação e os golpes
 * seguidos escolhem o arranjo. Continua tocando com o jogo parado, abafada pelas telas.
 */
UCLASS()
class PROJETOMINDUE_API UMindMusic : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMindMusic& Get(const UWorld& World) { return *World.GetSubsystem<UMindMusic>(); }

	/** Passa a seguir a partida e o combate deste herói. */
	void Follow(const AMindHero& InHero);
	/** Troca de música em `Fade` segundos. `menu`, `combo` (a da luta) ou nenhuma. */
	void Play(FName Id, double Fade);
	FName GetPlaying() const { return Playing; }

	/** Uma tela se abriu sobre a luta: a música e a praça soam como atrás de uma porta. */
	void Muffle(bool bOn);
	bool IsMuffled() const { return bMuffled; }

	/** O arranjo que se ouve agora, de 0 (lento) a 7 (metal). */
	int32 GetLevel() const;
	/** A batida, de 0 a 1, mais forte quanto mais pesada a música: a interface pulsa junto. */
	double GetPulse() const;
	/** Tempo da música da luta desde que ela começou, contando as voltas. */
	double GetClock() const { return Clock; }
	const FMindConductor& GetConductor() const { return Conductor; }

	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickable() const override { return Hero != nullptr; }
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
	void HandleScene(EMindScene Scene);
	void HandlePosition(FName, const FMetaSoundOutput& Output);
	void AdvanceFades(double Real);
	void AdvanceClock(double Real);
	/** Leva ao som o volume de cada arranjo que mudou. */
	void Send();

	UPROPERTY(Transient)
	TObjectPtr<const AMindHero> Hero;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> Door;

	FMindConductor Conductor;
	FName Playing;
	bool bMuffled = false;
	/** A que toca e a que sai. */
	UPROPERTY(Transient)
	FMindMusicVoice Voices[2];

	int32 Current = 0;
	TArray<double> Sent;

	double Clock = 0.0;
	/** Em que ponto da gravação a música está, e o último já contado no relógio. */
	double Position = 0.0;
	double Counted = 0.0;
	double Duration = 0.0;
};
