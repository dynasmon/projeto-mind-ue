#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindLessons.generated.h"

class AMindHero;
class UMindTarget;
struct FMindAttack;
struct FMindHit;
struct FMindTask;

/** As lições do treino: cada uma se cumpre com a própria ação, e cada classe tem as suas (scripts/core/game.gd). */
UCLASS()
class PROJETOMINDUE_API UMindLessons : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMindLessons& Get(const UWorld& World) { return *World.GetSubsystem<UMindLessons>(); }

	/** Começa a observar o herói. */
	void Follow(AMindHero& InHero);

	/** As lições da classe em uso. */
	const TArray<FMindTask>& GetTasks() const;
	bool IsDone(FName Id) const { return Done.Contains(Id); }
	/** Quantas da classe em uso já foram cumpridas. */
	int32 CountDone() const;
	/** O treino recomeça: tudo por fazer. */
	void Reset();

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnDone, FName);
	/** Cumpriu uma das lições da classe em uso. */
	FOnDone OnDone;
	/** Recomeçou a lista. */
	FSimpleMulticastDelegate OnReset;

private:
	/** Só vale no treino, uma vez, e se a classe em uso tem esta lição. */
	void Complete(FName Id);
	void HandleAttack(const FMindAttack& Attack);
	void HandleHit(const FMindHit& Hit);

	UPROPERTY(Transient)
	TObjectPtr<AMindHero> Hero;

	TSet<FName> Done;
	/** Acertos seguidos em quem estava no ar. */
	int32 AirHits = 0;
	/** A magia em curso e quem ela já atingiu. */
	FName Cast;
	TSet<TWeakObjectPtr<UMindTarget>> Struck;
	/** Os focos com que já soltou magia. */
	TSet<FName> Foci;
};
