#pragma once

#include "Animation/MindWeight.h"
#include "Subsystems/WorldSubsystem.h"
#include "MindProps.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

/**
 * Os adereços da praça sentem a luta. Sacos de lixo, papelões, pneus e caixotes soltos, que no original o herói atravessava, são
 * empurrados por quem passa e voam com golpes e ondas de choque; o que barra o caminho (pilhas de caixotes, barris, latas) balança no lugar.
 * É só imagem: nada aqui segura alguém nem muda por onde se anda.
 */
UCLASS()
class PROJETOMINDUE_API UMindProps : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMindProps& Get(const UWorld& World) { return *World.GetSubsystem<UMindProps>(); }

	/** Procura no nível os adereços com as marcas `solto` e `balanca` (Scripts/receitas.py). É feito uma vez, quando a partida começa. */
	void FindProps();
	/** Um golpe: quem está perto de `At` sai na direção de `Push`, em cm/s. Um `Push` só para cima joga para fora do centro. */
	void Strike(const FVector& At, double Radius, const FVector& Push);
	/** Uma onda que se abre até `Radius` em `Time` segundos: empurra cada um quando passa por ele. `Force` na escala de FMindShock. */
	void Wave(const FVector& At, double Radius, double Force, double Time);
	/** Tudo de volta ao lugar. */
	void Restore();

	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnKnocked, const FVector& /*onde*/, bool /*solto*/, double /*velocidade, em cm/s*/);
	/** O adereço que mais sentiu um golpe. */
	FOnKnocked OnKnocked;

	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
	/** Peça leve: a caixa anda com a física e leva a malha. */
	struct FLoose
	{
		TWeakObjectPtr<UBoxComponent> Shell;
		FTransform Home;
		/** Do centro à beirada, em cm. */
		double Reach = 0.0;
	};

	/** Peça pesada: inclina e volta. */
	struct FRocker
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		FTransform Home;
		/** Meio da base, em que ela se apoia. */
		FVector Foot = FVector::ZeroVector;
		FVector Center = FVector::ZeroVector;
		double Reach = 0.0;
		/** Inclinação, em radianos, em volta de um eixo deitado. */
		FMindSpring Tilt;
		bool bAwake = false;
	};

	struct FWave
	{
		FVector At = FVector::ZeroVector;
		double Radius = 0.0;
		double Speed = 0.0;
		double Time = 0.0;
		double Age = 0.0;
	};

	void AddLoose(UStaticMeshComponent& Mesh);
	void AddRocker(UStaticMeshComponent& Mesh);
	/** Quem tem a beirada entre `From` e `To` cm de `At` leva o tranco, mais fraco quanto mais longe. */
	void Knock(const FVector& At, double From, double To, double Radius, double Speed, const FVector& Along);
	/** Quem anda abre caminho entre as peças leves. */
	void Shove(double Delta);
	void Rock(double Delta);

	TArray<FLoose> Loose;
	TArray<FRocker> Rockers;
	TArray<FWave> Waves;
};
