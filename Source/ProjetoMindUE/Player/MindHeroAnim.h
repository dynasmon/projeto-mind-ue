#pragma once

#include "Animation/MindAnimInstance.h"
#include "Player/MindHeroRig.h"
#include "MindHeroAnim.generated.h"

class AMindHero;
enum class EMindJump : uint8;
struct FMindAttack;

/** Pose do herói: os clipes misturados e, por cima, a camada procedural. */
USTRUCT()
struct FMindHeroAnimProxy : public FMindAnimProxy
{
	GENERATED_BODY()

	FMindHeroAnimProxy() = default;
	explicit FMindHeroAnimProxy(UAnimInstance* Instance) : FMindAnimProxy(Instance) {}

	virtual void PreEvaluateAnimation(UAnimInstance* Instance) override;

	FMindRigOutput Output;

protected:
	virtual void FindBones(const FBoneContainer& Bones) override { Rig.FindBones(Bones); }
	virtual void Adjust(FPoseContext& Pose, double Elapsed) override { Rig.Apply(Pose.Pose, GetComponentTransform(), Input, Elapsed, Output); }

private:
	FMindRigInput Input;
	FMindHeroRig Rig;
};

/**
 * Escolhe e mistura as animações do herói pelo estado do movimento (scripts/player/hero_animator.gd).
 * Nos golpes, a preparação cabe no tempo de resposta do combate; a finalização toca em ritmo natural
 * e pode ser cancelada pelo golpe seguinte.
 */
UCLASS()
class PROJETOMINDUE_API UMindHeroAnim : public UMindAnimInstance
{
	GENERATED_BODY()

	friend FMindHeroAnimProxy;

public:
	void PlayAttack(const FMindAttack& Attack, double HitDelay, double Duration);
	void PlayJump(EMindJump Kind, bool bDirected);
	/** `Impact` em cm/s. */
	void PlayLanding(double Impact);
	/** `Away`: para onde o golpe empurra, no mundo. */
	void PlayHurt(bool bHeavy, const FVector& Away);
	/** O coice de um tiro: 0 é a mão esquerda, 1 a direita. */
	void PlayRecoil(int32 Side);
	void PlayDeath();
	/** Pose parada do especial: a arrancada antes de sumir, ou ajoelhado na volta. */
	void PlayRequiem(bool bKneeling);
	/** Especial do mago: sobe do chão ou, `bFloating`, paira lá em cima. */
	void PlayLevitate(bool bFloating);
	void Cancel();

	bool IsAttacking() const { return Phase != EPhase::Free; }
	/** Um golpe recebido ainda está sendo sentido. */
	bool IsReacting() const { return bReacting && Busy > 0.0; }
	/** Giro extra do corpo num golpe em volta toda, em graus. */
	double GetBodySpin() const { return Spin; }

	/** Os pés procuram o chão. Desligar só para comparar. */
	bool bFootIk = true;
	/** O corpo e a arma pesam. Desligar só para comparar. */
	bool bWeight = true;

	virtual void NativePostEvaluateAnimation() override;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FMindHeroAnimProxy(this); }
	virtual FName GetCatalogId() const override { return TEXT("Hero"); }
	virtual void Decide(double Delta) override;

private:
	enum class EPhase : uint8 { Free, Windup, Recover };

	void OneShot(FName Clip, double Blend, double Speed, double From, double To, TOptional<double> Hold = {});
	void Loop(FName Clip, double Blend, double Speed = 1.0);
	void Hold(FName Clip, double Time, double Blend);
	void Locomote(const AMindHero& Hero, double Delta);
	void Fidget(const AMindHero& Hero, double Delta);
	void UpdateRig(const AMindHero& Hero, double Delta);

	EPhase Phase = EPhase::Free;
	/** Velocidade do clipe na preparação e na finalização. */
	double WindupSpeed = 1.0;
	double RecoverSpeed = 1.0;
	double WindupAge = 0.0;
	double WindupTime = 0.0;
	/** A preparação acelera até o impacto. */
	bool bEased = true;
	/** O tranco do impacto, de 0 a 1. */
	double Blow = 0.0;
	double HitTime = 0.0;
	double RecoverTime = 0.0;
	double RecoverAge = 0.0;
	/** Tempo que falta de um clipe solto: pouso, pulo, reação. */
	double Busy = 0.0;
	double IdleTime = 0.0;
	bool bReacting = false;
	double Spin = 0.0;
	double SpinTurn = 0.0;
	double SpinAge = 0.0;
	double SpinTime = 0.0;

	FMindRigInput RigInput;
};
