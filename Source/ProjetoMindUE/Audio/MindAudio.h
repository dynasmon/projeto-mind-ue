#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindAudio.generated.h"

class UAudioComponent;
class USoundAttenuation;

/**
 * Banco de sons, com os limites do original (scripts/core/sfx.gd): quantas vozes cada som pode ter, de quanto em quanto
 * tempo ele toca e quanto o tom varia. A mesma gravação nunca toca duas vezes seguidas.
 */
UCLASS()
class PROJETOMINDUE_API UMindAudio : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

	/** Toca num ponto do mundo. Falso se o som acabou de tocar ou se já há vozes demais dele. `Volume` em dB, somado ao do banco. */
	bool PlayAt(FName Id, const FVector& At, double Volume = 0.0, double Pitch = 1.0);
	/** Toca igual nos dois ouvidos. */
	bool Play(FName Id, double Volume = 0.0, double Pitch = 1.0);
	/** Som contínuo. Sem lugar, é ouvido na praça inteira. `bWide`: alcança o dobro, como o dos portões. */
	UAudioComponent* Loop(FName Id, double Volume, const FVector* At = nullptr, bool bWide = false);
	void StopAll();

	/** Vozes que estão tocando este som agora. */
	int32 CountVoices(FName Id) const;
	/** Número da última gravação tocada, a partir de 1. */
	int32 GetVariation(FName Id) const { return Recent.FindRef(Id).Variation; }

private:
	bool Start(FName Id, const FVector* At, double Volume, double Pitch);
	/** Os volumes das opções, um por canal. */
	void SetVolumes() const;

	struct FVoice
	{
		FName Id;
		double Until = 0.0;
		TWeakObjectPtr<UAudioComponent> Sound;
	};
	struct FRecent
	{
		double Time = -1.0e6;
		int32 Variation = 0;
	};

	FDelegateHandle Following;
	TArray<FVoice> Voices;
	TMap<FName, FRecent> Recent;

	/** Como o som some com a distância: os do combate, os do fogo e os dos portões. */
	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> Far;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> Close;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> Wide;
};
