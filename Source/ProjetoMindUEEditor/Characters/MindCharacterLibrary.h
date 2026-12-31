#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MindCharacterLibrary.generated.h"

class UPhysicsAsset;
class USkeletalMesh;
class UStaticMesh;
class UTexture2DArray;

/** Uma cápsula, medida nos vértices que estes ossos levam. */
USTRUCT(BlueprintType)
struct FMindRagdollShape
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	TArray<FName> Bones;

	/** A cápsula segue do primeiro osso para este. Vazio: segue o lado mais comprido da carne. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	FName Toward;

	/** Atravessa o corpo de um lado ao outro, como o peito. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	bool bAcross = false;

	/** Só contam os vértices até esta distância do primeiro osso, em cm. Zero: todos. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	float Reach = 0.0f;

	/** Chifres, orelhas e capa: contam para o tamanho na tela, mas não encostam em nada nem pesam. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	bool bOrnament = false;
};

/** Uma parte do corpo de quem cai, e a junta que a prende à de cima. */
USTRUCT(BlueprintType)
struct FMindRagdollPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	FName Bone;

	/** A parte de cima. Vazio: solta, como a arma que escapa da mão. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	FName Parent;

	/** O osso em que esta parte termina. Vazio: termina para cima, como a cabeça. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	FName Tip;

	/** Só importa a proporção entre as partes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	float Mass = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	TArray<FMindRagdollShape> Shapes;

	/** Dobradiça: a menor e a maior dobra, em graus, contadas do membro esticado. Zero nos dois: a junta gira em cone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	FVector2D Bend = FVector2D::ZeroVector;

	/** Eixo da dobradiça na malha (frente +Y, cima +Z, esquerda +X). Zero: o da dobra que a pose de descanso já tem. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	FVector Hinge = FVector::ZeroVector;

	/** Cone: para onde a parte aponta no meio do alcance (zero: para onde já aponta) e quanto se afasta dali, em graus, para a frente e para os lados. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	FVector Middle = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	FVector2D Cone = FVector2D::ZeroVector;

	/** Torção para cada lado, em graus. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mind")
	float Twist = 0.0f;
};

/** O que `Scripts/importar_personagens.py` precisa e o Python do editor não alcança. */
UCLASS()
class UMindCharacterLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Monta o corpo físico da malha, com cada cápsula medida nos vértices dela, e o liga a ela. Partes sem carne nesta malha ficam de fora. */
	UFUNCTION(BlueprintCallable, Category = "Mind|Personagens")
	static UPhysicsAsset* BuildRagdoll(USkeletalMesh* Mesh, const FString& Package, const TArray<FMindRagdollPart>& Parts);

	/**
	 * Refaz os níveis de detalhe da malha. Cada um: que parte dos triângulos fica (X) e abaixo de que tamanho na tela ele entra (Y).
	 * Os reflexos e a luz indireta usam do nível `RayTracingLevel` em diante.
	 */
	UFUNCTION(BlueprintCallable, Category = "Mind|Personagens")
	static bool BuildLevels(USkeletalMesh* Mesh, const TArray<FVector2D>& Levels, int32 RayTracingLevel);

	/** O mesmo para uma malha sem ossos, como as armas. */
	UFUNCTION(BlueprintCallable, Category = "Mind|Personagens")
	static bool BuildStaticLevels(UStaticMesh* Mesh, const TArray<FVector2D>& Levels);

	/** Empilha imagens do mesmo tamanho, com quatro canais de dados, num conjunto que o material lê pelo número da camada. */
	UFUNCTION(BlueprintCallable, Category = "Mind|Personagens")
	static UTexture2DArray* BuildTextureArray(const FString& Package, const TArray<FString>& Files);
};
