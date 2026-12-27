#pragma once

#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/MindClipPlayer.h"
#include "MindAnimInstance.generated.h"

class UMindCatalog;

/**
 * Calcula a pose fora da thread do jogo: mistura os clipes e chama a camada procedural.
 * Trabalha com uma cópia do que o jogo decidiu no quadro; nada do que está aqui é escrito enquanto a conta corre.
 */
USTRUCT()
struct PROJETOMINDUE_API FMindAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FMindAnimProxy() = default;
	explicit FMindAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreEvaluateAnimation(UAnimInstance* Instance) override;
	virtual bool Evaluate(FPoseContext& Output) override;

protected:
	/** Uma vez por esqueleto: guarda os índices dos ossos. */
	virtual void FindBones(const FBoneContainer& Bones) {}
	virtual void Adjust(FPoseContext& Output, double Elapsed) {}

private:
	FMindClipPlayer Clips;
	/** Segundos desde a última pose. */
	double Delta = 0.0;
	TOptional<uint16> BonesSerial;
};

/** Base dos corpos animados por código: clipes tocados pelo nome do original, com uma camada procedural por cima. */
UCLASS(Abstract)
class PROJETOMINDUE_API UMindAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

	friend FMindAnimProxy;

public:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** Clipe em curso, pelo nome do original. */
	FName GetClip() const { return Current; }
	double GetClipTime() const { return Clips.GetTime(); }
	const UAnimSequence& FindClip(FName Name) const;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FMindAnimProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override { delete Proxy; }

	/** Decide o que tocar. Os clipes avançam logo depois. */
	virtual void Decide(double Delta) {}
	virtual FName GetCatalogId() const PURE_VIRTUAL(UMindAnimInstance::GetCatalogId, return NAME_None;);

	void Play(FName Clip, double Blend, double Speed = 1.0, double From = 0.0, double To = -1.0);

	FMindClipPlayer Clips;
	FName Current;

private:
	double Pending = 0.0;
};
