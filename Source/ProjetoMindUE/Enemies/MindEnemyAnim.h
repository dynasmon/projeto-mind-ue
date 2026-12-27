#pragma once

#include "Animation/MindAnimInstance.h"
#include "Animation/MindStrands.h"
#include "Enemies/MindFlex.h"
#include "MindEnemyAnim.generated.h"

/** Pose do inimigo: o clipe e, por cima, o tronco que cede, a cabeça que procura o jogador e a capa do senhor da guerra. */
USTRUCT()
struct FMindEnemyAnimProxy : public FMindAnimProxy
{
	GENERATED_BODY()

	FMindEnemyAnimProxy() = default;
	explicit FMindEnemyAnimProxy(UAnimInstance* Instance) : FMindAnimProxy(Instance) {}

	virtual void PreEvaluateAnimation(UAnimInstance* Instance) override;

protected:
	virtual void FindBones(const FBoneContainer& Bones) override;
	virtual void Adjust(FPoseContext& Output, double Elapsed) override;

private:
	FMindFlexInput Input;
	FMindFlex Flex;
	FMindStrands Cape;
	bool bCape = false;
	TArray<FCompactPoseBoneIndex> CapeBones;
	/** Os ossos que seguram a capa e, com o corpo entregue à física, onde eles vão estar no fim do quadro. */
	TArray<FCompactPoseBoneIndex> Holders;
	TArray<FTransform> Fallen;
	/** O chão embaixo de cada ponta da capa. */
	TArray<double> Grounds;
	FTransform ToWorld;
	FVector Wind = FVector::ZeroVector;
};

/** Toca o que as regras do inimigo pedem. Durante um ataque, o clipe segue o relógio dele: a arma toca o alvo quando o dano acontece. */
UCLASS()
class PROJETOMINDUE_API UMindEnemyAnim : public UMindAnimInstance
{
	GENERATED_BODY()

	friend FMindEnemyAnimProxy;

public:
	/** Um clipe que se repete; se já for o atual, só muda a velocidade. */
	void Loop(FName Clip, double Blend, double Speed = 1.0);
	void Once(FName Clip, double Blend, double Speed = 1.0, double From = 0.0, double To = -1.0);
	/** Segura o clipe no instante pedido. */
	void Pose(FName Clip, double Time);
	bool IsPlaying() const { return Clips.IsPlaying(); }

	FMindFlexInput Flex;
	/** A física é que move o corpo: a capa pende dele, não do clipe. */
	bool bLoose = false;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FMindEnemyAnimProxy(this); }
	virtual FName GetCatalogId() const override;
};
