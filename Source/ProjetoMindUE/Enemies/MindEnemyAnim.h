#pragma once

#include "Animation/MindAnimInstance.h"
#include "Enemies/MindFlex.h"
#include "MindEnemyAnim.generated.h"

/** Pose do inimigo: o clipe e, por cima, o tronco que cede e a cabeça que procura o jogador. */
USTRUCT()
struct FMindEnemyAnimProxy : public FMindAnimProxy
{
	GENERATED_BODY()

	FMindEnemyAnimProxy() = default;
	explicit FMindEnemyAnimProxy(UAnimInstance* Instance) : FMindAnimProxy(Instance) {}

	virtual void PreEvaluateAnimation(UAnimInstance* Instance) override;

protected:
	virtual void FindBones(const FBoneContainer& Bones) override { Flex.FindBones(Bones); }
	virtual void Adjust(FPoseContext& Output, double Elapsed) override { Flex.Apply(Output.Pose, Input, Elapsed); }

private:
	FMindFlexInput Input;
	FMindFlex Flex;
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

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FMindEnemyAnimProxy(this); }
	virtual FName GetCatalogId() const override { return TEXT("Goblin"); }
};
