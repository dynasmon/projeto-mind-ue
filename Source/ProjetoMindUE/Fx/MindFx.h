#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindFx.generated.h"

class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UMindHand;
class UMindTail;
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

/** Anel que desvia o que está atrás dele. */
struct FMindShock
{
	FVector At = FVector::ZeroVector;
	double Radius = 100.0;
	FLinearColor Color = FLinearColor::White;
	double Force = 1.0;
	double Time = 0.3;
	bool bFlat = false;
	/** Só a cor, sem miolo branco: a cor que o preto e branco do especial poupa. */
	bool bPure = false;
};

/** Coluna de luz que cai do alto e afina. */
struct FMindPillar
{
	FVector At = FVector::ZeroVector;
	double Radius = 100.0;
	double Tall = 300.0;
	FLinearColor Color = FLinearColor::White;
	double Time = 0.6;
	/** 0 neblina, 1 facho. */
	double Hard = 0.6;
	/** Velocidade das estrias. */
	double Flow = 1.6;
	/** Segundos até tocar o chão. */
	double Drop = 0.10;
};

/** Selo luminoso no chão. */
struct FMindSigil
{
	/** O número é o desenho em Shaders/MindSpell.ush. */
	enum class EStyle : uint8 { Moon = 0, Rose = 1, Storm = 2, Cathedral = 3, Danger = 4 };
	EStyle Style = EStyle::Rose;
	FVector At = FVector::ZeroVector;
	double Radius = 100.0;
	FLinearColor Color = FLinearColor::White;
	double Time = 1.0;
	/** Segundos até abrir. */
	double Open = 0.25;
	/** Radianos por segundo. */
	double Spin = 0.6;
	bool bPure = false;
	/** Quanto aparece, de 0 a 1. */
	double Alpha = 1.0;
};

/** O número é o desenho em Shaders/MindFx.ush. */
enum class EMindMark : uint8 { Cracks, Blood, Storm };

/** Uma cópia num grupo de corpos iguais. */
struct FMindCopy
{
	FTransform At;
	/** Quanto espera para brotar, de 0 a 1 do tempo do grupo. */
	float Delay = 0.0f;
	/** O desenho dos veios, diferente em cada uma. */
	float Seed = 0.0f;
};

/** Peça acesa até alguém a soltar. Vazia, ou de uma peça que já foi para outro uso, os pedidos não fazem nada. */
struct FMindFxHandle
{
	enum class EPool : uint8 { None, Piece, Swarm, Lamp, Stain, Tail };
	EPool Pool = EPool::None;
	int32 Index = 0;
	uint32 Serial = 0;
};

/**
 * Tudo o que brilha, voa, brota ou mancha e não faz parte de um personagem (scripts/fx/fx.gd e spell_fx.gd).
 * Cada peça recebe os números uma vez, quando nasce; daí em diante o material faz o resto na placa de vídeo.
 * As peças são reaproveitadas: depois dos primeiros golpes nada novo é criado.
 */
UCLASS()
class PROJETOMINDUE_API UMindFx : public UTickableWorldSubsystem
{
	GENERATED_BODY()

	static constexpr double LampFog = 0.6;

public:
	// --- somem sozinhas ---

	/**
	 * Um jato de partículas, pelo nome da receita em Scripts/importar_efeitos.py: `sparks`, `smoke`, `mote`, `debris`...
	 * `Amount`: fração que aparece. `Reach`: tamanho da fonte, em cm; zero usa o da receita.
	 */
	void Burst(FName Key, const FVector& At, const FVector& Direction, const FLinearColor& Tint = FLinearColor::White, double Amount = 1.0, double Reach = 0.0);
	void Sprite(const FMindSprite& Sprite);
	/** Clarão que ilumina a cena. `Energy` na escala da Godot, `Range` em cm. */
	void Flash(const FVector& At, const FLinearColor& Color, double Energy, double Range, double Time);
	/** Arco do golpe em volta de quem olha para `Yaw`. `Tilt`: inclinação em graus, no sentido de FMindAttack::CrescentTilt. */
	void Crescent(const FVector& At, double Yaw, double Tilt, double Radius, const FLinearColor& Color, double Time);
	void Shock(const FMindShock& Shock);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnShock, const FMindShock&);
	/** Toda onda que se vê passa por aqui: quem está solto na praça se mexe com ela. */
	FOnShock OnShock;
	void Pillar(const FMindPillar& Pillar);
	void Sigil(const FMindSigil& Sigil);
	/** Mancha ou rachadura no chão. `Open`: segundos até abrir. */
	void Mark(EMindMark Kind, const FVector& At, double Radius, const FLinearColor& Color, double Time, double Open);
	/** Risco de um tiro. */
	void Beam(const FVector& From, const FVector& To, const FLinearColor& Color, double HalfWidth, double Time);
	/** Descarga elétrica. `Jag`: quanto se afasta da reta, em fração do comprimento. */
	void Bolt(const FVector& From, const FVector& To, const FLinearColor& Color, double HalfWidth, double Time, double Jag);
	/** Caveira de fumaça que sobe encarando `Yaw` e se desfaz. */
	void Haunt(const FVector& At, double Yaw, double Size, const FLinearColor& Color, double Time);
	/** Pós-imagem: cópia parada da pose, que se desfaz em fumaça. `At`: onde a malha aparece; vazio, no lugar do corpo. */
	void Ghost(TArrayView<const TObjectPtr<USkeletalMeshComponent>> Parts, const FLinearColor& Color, double Time, TOptional<FTransform> At = {});
	/** Corpos que brotam do chão em `Grow` segundos, ficam `Stay` e se desfazem em `Fade`: `mesh_spire` com `body_spire`, `mesh_thorn_a` com `body_thorn`. */
	void Sprout(FName Mesh, FName Material, TArrayView<const FMindCopy> Copies, const FLinearColor& Color, double Grow, double Stay, double Fade);
	/** A mão do abismo, enquanto alguém pedir a cada quadro. `Yaw`: para onde a palma olha. `Rise`, `Grip` e `Life`: quanto subiu, se fechou e resta dela, de 0 a 1. */
	void Hand(const FVector& At, double Yaw, const FLinearColor& Color, double Rise, double Grip, double Life);

	// --- ficam até serem soltas ---

	/** Jato que não para. As partículas ficam para trás quando a fonte anda. */
	FMindFxHandle Stream(FName Key, const FVector& At, const FLinearColor& Tint, double Amount, double Reach = 0.0);
	/** `Fog`: quanto ela acende a neblina em volta. */
	FMindFxHandle HoldLamp(const FVector& At, const FLinearColor& Color, double Energy, double Range, double Fog = LampFog);
	/** Malha com um material dos efeitos: `mesh_skull` com `skull`, `mesh_ball` com `orb`, `mesh_moon` com `body_moon`. */
	FMindFxHandle HoldMesh(FName Mesh, FName Material, const FTransform& At, const FLinearColor& Color, const FVector4f& Shape = FVector4f(ForceInitToZero));
	/** Arco de energia que voa. Depois de `Stay` segundos, some em `Fade`. */
	FMindFxHandle HoldCrescent(const FTransform& At, const FLinearColor& Color, double Stay, double Fade);
	/** Corte reto, que só tem a cor pedida. */
	FMindFxHandle HoldCut(const FVector& From, const FVector& To, const FLinearColor& Color, double HalfWidth);
	/** Facho e descarga que ligam dois pontos até serem soltos; `Stretch` os leva junto. */
	FMindFxHandle HoldBeam(const FVector& From, const FVector& To, const FLinearColor& Color, double HalfWidth);
	FMindFxHandle HoldBolt(const FVector& From, const FVector& To, const FLinearColor& Color, double HalfWidth, double Jag);
	/** Muitos corpos iguais que se mexem juntos. Com `Grow`, brotam nesse tempo, contado depois de `Wait`. */
	FMindFxHandle HoldSwarm(FName Mesh, FName Material, TArrayView<const FMindCopy> Copies, const FLinearColor& Color, double Wait = 0.0, double Grow = 0.0);
	/** O tempo do selo não conta. */
	FMindFxHandle HoldSigil(FMindSigil Sigil);
	/** Círculo de perigo; enche conforme `Fill`. */
	FMindFxHandle HoldDanger(const FVector& At, double Radius, const FLinearColor& Color);
	/** Cauda pelos lugares por onde passou nos últimos `Seconds`. */
	FMindFxHandle HoldTail(const FLinearColor& Color, double HalfWidth, double Seconds);

	void Move(const FMindFxHandle& Handle, const FTransform& At);
	void MoveSwarm(const FMindFxHandle& Handle, TArrayView<const FTransform> Places);
	/** Novas pontas de um facho, corte ou descarga. */
	void Stretch(const FMindFxHandle& Handle, const FVector& From, const FVector& To);
	/** Os quatro números do material: no sol negro, metade do lado em cm, raio do disco, força da lente e quanto ele já nasceu. */
	void Form(const FMindFxHandle& Handle, const FVector4f& Shape);
	/** Quanto falta para o golpe, de 0 a 1, num círculo de perigo. */
	void Fill(const FMindFxHandle& Handle, double Share);
	/** Força de uma luz ou de um selo, de 0 a 1. */
	void Dim(const FMindFxHandle& Handle, double Force);
	/** Força, de 0 a 1, e meia largura de um corte. */
	void Tune(const FMindFxHandle& Handle, double Force, double HalfWidth);
	/** `Fade`: segundos até sumir. */
	void Release(FMindFxHandle& Handle, double Fade = 0.0);

	/** Usa uma vez cada efeito, atrás da tela de carregamento. `At` tem de estar diante da câmera: o que não é desenhado não fica pronto. */
	void WarmUp(const FVector& At);
	/** Apaga tudo no próximo quadro. */
	void Clear();

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

	/** Peças em uso, para medir. `Ahead`: só as que ainda estarão acesas daqui a tantos segundos. */
	int32 CountActive(double Ahead = 0.0) const;
	/** Altura do chão embaixo do ponto; muito abaixo dele se não houver. */
	double GetFloor(const FVector& At) const;

private:
	/** Números que o material de cada peça recebe, nas posições de Scripts/mind_materiais_efeitos.py. */
	struct FLook
	{
		FLinearColor Tint = FLinearColor::White;
		/** Nascimento, duração, sorteio e fração que aparece. */
		FVector4f Clock = FVector4f(ForceInitToZero);
		FVector4f Shape = FVector4f(ForceInitToZero);
		FVector4f Reach = FVector4f(ForceInitToZero);
	};
	struct FEntry
	{
		double Until = 0.0;
		/** Muda a cada uso: um pedido de quem já perdeu a peça não a alcança. */
		uint32 Serial = 0;
	};
	struct FPiece : FEntry
	{
		TWeakObjectPtr<UStaticMeshComponent> Component;
		FLook Look;
		/** Vida de cada partícula de um jato que não para; 0 nas outras peças. */
		double StreamLife = 0.0;
	};
	struct FSwarm : FEntry
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		FLook Look;
	};
	struct FLamp : FEntry
	{
		TWeakObjectPtr<UPointLightComponent> Light;
		double Born = 0.0;
		/** Segundos até apagar; 0 enquanto alguém a segura. */
		double Time = 0.0;
		double Peak = 0.0;
	};
	/** Manchas e selos: os dois são decalques. */
	struct FStain : FEntry
	{
		TWeakObjectPtr<UDecalComponent> Decal;
		TWeakObjectPtr<UMaterialInstanceDynamic> Mark;
		TWeakObjectPtr<UMaterialInstanceDynamic> Sigil;
		double Radius = 0.0;
	};
	struct FTail : FEntry
	{
		TWeakObjectPtr<UMindTail> Strip;
	};
	struct FGhost
	{
		/** A primeira guarda a pose; as outras a seguem. */
		TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts;
		double Until = 0.0;
	};

	AActor& GetHolder();
	static void Send(UPrimitiveComponent& Piece, const FLook& Look);
	/** Uma malha livre, já no lugar, com cor, relógio e forma. */
	FMindFxHandle Place(FName Mesh, UMaterialInterface* Material, const FTransform& At, const FLook& Look, double Seconds);
	FMindFxHandle Group(FName Mesh, FName Material, TArrayView<const FMindCopy> Copies, const FLook& Look, double Seconds);
	FMindFxHandle Light(const FVector& At, const FLinearColor& Color, double Energy, double Range, double Time, double Fog = LampFog);
	/** Um decalque livre, no chão, com o material de mancha ou o de selo. */
	FStain& Stamp(bool bSigil, const FVector& At, double Radius, double Seconds);
	FStain& Seal(const FMindSigil& Sigil);
	FGhost MakeGhost(TArrayView<const TObjectPtr<USkeletalMeshComponent>> Parts);
	double Now() const;
	FVector GetCamera() const;
	/** Quem ainda é dono da peça; nulo se ela já foi para outro uso. */
	template <typename T>
	static T* Find(TArray<T>& Pool, const FMindFxHandle& Handle, FMindFxHandle::EPool Kind);
	template <typename T>
	static FMindFxHandle Give(TArray<T>& Pool, T& Entry, FMindFxHandle::EPool Kind);

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;

	/** Os materiais de todos os decalques: cada um só segura o que está usando. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Paints;

	TArray<FPiece> Pieces;
	TArray<FSwarm> Swarms;
	TArray<FLamp> Lamps;
	TArray<FStain> Stains;
	TArray<FTail> Tails;
	TArray<FGhost> Ghosts;
	TWeakObjectPtr<UMindHand> Palm;
	double PalmUntil = 0.0;
};
