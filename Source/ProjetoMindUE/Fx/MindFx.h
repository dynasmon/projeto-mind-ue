#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindFx.generated.h"

class UDecalComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UPoseableMeshComponent;
class UPrimitiveComponent;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** Figura solta que cresce e some: um quadrado de frente para a câmera ou deitado no chão. */
struct FMindSprite
{
	/** `flare`, `impact`, `ring` ou `glow`. */
	FName Key;
	FVector At = FVector::ZeroVector;
	FLinearColor Color = FLinearColor::White;
	/** Tamanho no começo e no fim, em cm. */
	double From = 10.0;
	double To = 100.0;
	double Time = 0.2;
	/** Quanto maior, mais cedo some. */
	double Fade = 2.0;
	bool bFlat = false;
};

enum class EMindMark : uint8 { Cracks, Blood };

/**
 * Tudo o que brilha, voa ou mancha e não faz parte de um corpo (scripts/fx/fx.gd e spell_fx.gd).
 * Cada peça recebe os números uma vez, quando nasce; daí em diante o material faz o resto na placa de vídeo.
 * As peças são reaproveitadas: depois dos primeiros golpes nada novo é criado.
 */
UCLASS()
class PROJETOMINDUE_API UMindFx : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * Um jato de partículas: `sparks`, `embers`, `straw`, `smoke`, `drops`, `mote`, `shade`, `miasma` ou `blood`.
	 * `Amount`: fração que aparece. `Reach`: tamanho da fonte, em cm; zero usa o da receita.
	 */
	void Burst(FName Key, const FVector& At, const FVector& Direction, const FLinearColor& Tint = FLinearColor::White, double Amount = 1.0, double Reach = 0.0);
	void Sprite(const FMindSprite& Sprite);
	/** Clarão que ilumina a cena. `Energy` na escala da Godot, `Range` em cm. */
	void Flash(const FVector& At, const FLinearColor& Color, double Energy, double Range, double Time);
	/** Arco do golpe, inclinado `Tilt` graus em volta de quem olha para `Yaw`. */
	void Crescent(const FVector& At, double Yaw, double Tilt, double Radius, const FLinearColor& Color, double Time);
	/** Anel que desvia o que está atrás dele. */
	void Shock(const FVector& At, double Radius, const FLinearColor& Color, double Force, double Time, bool bFlat = false);
	/** Mancha ou rachadura no chão. `Open`: segundos até abrir. */
	void Mark(EMindMark Kind, const FVector& At, double Radius, const FLinearColor& Color, double Time, double Open);
	/** Pós-imagem: cópia parada da pose, que se desfaz em fumaça. */
	void Ghost(TArrayView<const TObjectPtr<USkeletalMeshComponent>> Parts, const FLinearColor& Color, double Time);

	/** Usa uma vez cada efeito, atrás da tela de carregamento. `At` tem de estar diante da câmera: o que não é desenhado não fica pronto. */
	void WarmUp(const FVector& At, TArrayView<const TObjectPtr<USkeletalMeshComponent>> Parts);
	/** Apaga tudo no próximo quadro. */
	void Clear();

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

	/** Peças em uso agora, para medir. */
	int32 CountActive() const;

private:
	struct FPiece
	{
		TWeakObjectPtr<UStaticMeshComponent> Component;
		double Until = 0.0;
	};
	struct FLamp
	{
		TWeakObjectPtr<UPointLightComponent> Light;
		double Born = 0.0;
		double Time = 1.0;
		double Peak = 0.0;
		bool bOn = false;
	};
	struct FStain
	{
		TWeakObjectPtr<UDecalComponent> Decal;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		double Until = 0.0;
	};
	struct FGhost
	{
		/** A primeira guarda a pose; as outras a seguem. */
		TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts;
		double Until = 0.0;
	};

	AActor& GetHolder();
	/** Uma malha livre, já no lugar, com cor, relógio e forma. */
	void Place(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& At, const FLinearColor& Tint, const FVector4f& Clock, const FVector4f& Shape, double Seconds);
	FGhost MakeGhost(TArrayView<const TObjectPtr<USkeletalMeshComponent>> Parts);
	double Now() const;
	/** Altura do chão embaixo do ponto. */
	double GetFloor(const FVector& At) const;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;

	TArray<FPiece> Pieces;
	TArray<FLamp> Lamps;
	TArray<FStain> Stains;
	TArray<FGhost> Ghosts;
};
