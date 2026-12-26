#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MindPhotoSubsystem.generated.h"

class ACameraActor;

/**
 * Fotografa as vistas de `Dados/vistas.json`, as mesmas das imagens da versão Godot, e fecha o jogo.
 * Só existe com `-MindFotos=<pasta>` na linha de comando, e nunca na versão final.
 */
UCLASS()
class UMindPhotoSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	struct FView
	{
		FString Name;
		FVector Location = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		double Fov = 0.0;
		double OrthoWidth = 0.0;
	};

	void Place(const FView& View);

	UPROPERTY()
	TObjectPtr<ACameraActor> Camera;

	TArray<FView> Views;
	FString Folder;
	int32 Current = INDEX_NONE;
	int32 Wait = 0;
	double Milliseconds = 0.0;
	bool bShot = true;
};
