#pragma once

#include "Components/PoseableMeshComponent.h"
#include "MindHand.generated.h"

/** A mão do abismo: rasga o chão com os dedos abertos e depois se fecha (pose_hand de scripts/fx/spell_fx.gd). */
UCLASS()
class UMindHand : public UPoseableMeshComponent
{
	GENERATED_BODY()

public:
	virtual void OnRegister() override;

	/** `Yaw`: para onde a palma olha, em graus. `Rise`: quanto já saiu do chão; `Grip`: quanto se fechou; os dois de 0 a 1. */
	void Pose(const FVector& At, double Yaw, double Rise, double Grip, double Time);

private:
	struct FJoint
	{
		int32 Bone = 0;
		FQuat Rest = FQuat::Identity;
		/** Eixo em que o dedo dobra, nos eixos do osso. */
		FVector Hinge = FVector::XAxisVector;
		/** Radianos com a mão aberta e com ela fechada. */
		double Open = 0.0;
		double Shut = 0.0;
		/** Cada falange treme no seu tempo. */
		double Phase = 0.0;
	};
	TArray<FJoint> Joints;
	/** Da malha para a mão em pé: o antebraço na origem, os dedos para cima e a palma para -Y. */
	FTransform Upright;
};
