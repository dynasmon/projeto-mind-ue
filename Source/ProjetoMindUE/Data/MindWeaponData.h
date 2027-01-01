#pragma once

#include "Data/MindTypes.h"
#include "Engine/DataAsset.h"
#include "Misc/Optional.h"
#include "MindWeaponData.generated.h"

/**
 * Convenção dos campos numéricos, seguida pelo importador e cobrada por `ProjetoMind.Dados.Unidades.Declaradas`:
 *   Units = "cm"         veio de metros (vale também para cm/s e cm/s2)
 *   Units = "s"          igual ao original
 *   Units = "deg", Rad   veio de radianos; sem `Rad`, já estava em graus
 *   Unidade = ...        o mesmo que Units, onde a Unreal não aceita Units: listas, mapas e cm/s2
 *   Giro                 sentido de rotação: troca de sinal, porque a Unreal usa a outra mão
 *   Adimensional         multiplicador, fração, peso ou cosseno
 */

/** Um golpe ou magia: números de combate e como a animação é tocada. */
USTRUCT()
struct FMindAttack
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Combate")
	FName Id;

	/** Trava o próximo golpe por este tempo, vezes o `SpeedMult` da arma. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Units = "s"))
	float Duration = 0.0f;

	/** Vezes o `DamageMult` da arma, arredondado. */
	UPROPERTY(EditAnywhere, Category = "Combate")
	int32 Damage = 0;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Units = "cm"))
	float RangeBonus = 0.0f;

	/** Usa o `DashRange` da arma no lugar do `AttackRange`. */
	UPROPERTY(EditAnywhere, Category = "Combate")
	bool bUseDashRange = false;

	/** Cosseno do meio ângulo do golpe; -1 acerta em volta toda. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Adimensional, ClampMin = "-1", ClampMax = "1"))
	float ArcCos = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Combate")
	EMindHitKind Kind = EMindHitKind::Normal;

	/** Velocidade vertical dada ao alvo. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Units = "cm/s"))
	float Lift = 0.0f;

	/** Avanço do personagem. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Units = "cm"))
	float Lunge = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Animação")
	FName Clip;

	/** O clipe começa aqui. */
	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Json = "t_from", Units = "s"))
	float ClipFrom = 0.0f;

	/** Instante do clipe em que a lâmina acerta. */
	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Json = "t_hit", Units = "s"))
	float ClipHit = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Json = "t_to", Units = "s"))
	float ClipTo = 0.0f;

	/** Fração de `Duration` em que a lâmina acerta. */
	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Adimensional))
	float HitFraction = 0.0f;

	/** Tempo da finalização depois do impacto. */
	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Units = "s"))
	float Recover = 0.0f;

	/** Voltas completas do corpo; positivo gira no sentido da guinada da Unreal (horário, visto de cima). */
	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Adimensional, Giro))
	float BodySpin = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Visual")
	FLinearColor Color = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Visual", meta = (Adimensional))
	float TrailWidth = 0.0f;

	/** Arco extra de energia. */
	UPROPERTY(EditAnywhere, Category = "Visual")
	bool bCrescent = false;

	/** Inclinação do arco em torno da frente do personagem; somar 180 o inverte. */
	UPROPERTY(EditAnywhere, Category = "Visual", meta = (Units = "deg", Giro))
	float CrescentTilt = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Visual", meta = (Adimensional))
	float CrescentScale = 0.0f;

	/** Regra e efeito da magia. Vazio nos golpes de espada. */
	UPROPERTY(EditAnywhere, Category = "Magia")
	FName Spell;

	UPROPERTY(EditAnywhere, Category = "Magia")
	FText DisplayName;

	UPROPERTY(EditAnywhere, Category = "Magia")
	FName Icon;

	UPROPERTY(EditAnywhere, Category = "Magia", meta = (Units = "s"))
	float Cooldown = 0.0f;

	/** Raio da área. */
	UPROPERTY(EditAnywhere, Category = "Magia", meta = (Units = "cm"))
	float Radius = 0.0f;

	/** Até onde a magia vai. */
	UPROPERTY(EditAnywhere, Category = "Magia", meta = (Units = "cm"))
	float Reach = 0.0f;

	/** Projéteis, pilares, luas... */
	UPROPERTY(EditAnywhere, Category = "Magia")
	int32 Count = 0;
};

/** Uma arma ou foco. Gerado de `Dados/armas.json`: para mudar de vez, editar o JSON e importar. */
UCLASS()
class PROJETOMINDUE_API UMindWeaponData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId(TEXT("MindWeapon"), Id); }

	/** O dano de um golpe com esta arma. A folga é para 30 x 1,05 dar 32 como no original: em `float`, 1,05 fica um nada abaixo. */
	int32 GetDamage(const FMindAttack& Attack) const { return FMath::RoundToInt32(Attack.Damage * DamageMult + 0.001); }

	UPROPERTY(EditAnywhere, Category = "Arma")
	FName Id;

	UPROPERTY(EditAnywhere, Category = "Arma", meta = (Json = "class_id"))
	EMindHeroClass HeroClass = EMindHeroClass::Warrior;

	/** Linha de apoio no arsenal. */
	UPROPERTY(EditAnywhere, Category = "Arma")
	FText KindLabel;

	/** Tema das magias (focos). */
	UPROPERTY(EditAnywhere, Category = "Arma")
	FText ThemeName;

	/** Cor das magias, das pós-imagens e do brilho. */
	UPROPERTY(EditAnywhere, Category = "Arma")
	FLinearColor Color = FLinearColor::White;

	/** Dano, alcance, velocidade e impacto no arsenal, de 0 a 1. Vazio: calcular pelos números. */
	UPROPERTY(EditAnywhere, Category = "Arma", meta = (Adimensional))
	TArray<float> Bars;

	UPROPERTY(EditAnywhere, Category = "Arma")
	FText DisplayName;

	UPROPERTY(EditAnywhere, Category = "Arma", meta = (MultiLine = "true"))
	FText Description;

	UPROPERTY(EditAnywhere, Category = "Arma")
	FName MeshName;

	UPROPERTY(EditAnywhere, Category = "Arma", meta = (Units = "cm"))
	float Length = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Units = "cm"))
	float AttackRange = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Units = "cm"))
	float DashRange = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Adimensional))
	float DamageMult = 0.0f;

	/** Multiplica a duração dos golpes: acima de 1 é mais lento. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Adimensional))
	float SpeedMult = 0.0f;

	/** Raio do arco de energia desenhado. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Units = "cm"))
	float ArcRadius = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Units = "s"))
	float Hitstop = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Adimensional))
	float Shake = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Combate")
	bool bTwoHanded = false;

	UPROPERTY(EditAnywhere, Category = "Combate")
	bool bHeavy = false;

	/** Parte do dano recebido que a arma absorve enquanto está equipada. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Adimensional))
	float Guard = 0.0f;

	/** Tolerância extra para continuar o combo. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Units = "s"))
	float ComboGrace = 0.0f;

	/** Posição da mão esquerda no cabo, no eixo da lâmina. */
	UPROPERTY(EditAnywhere, Category = "Empunhadura", meta = (Units = "cm"))
	float LeftGrip = 0.0f;

	/** Início do rastro na lâmina. */
	UPROPERTY(EditAnywhere, Category = "Empunhadura", meta = (Units = "cm"))
	float BladeFrom = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Empunhadura")
	FName IdleClip;

	UPROPERTY(EditAnywhere, Category = "Empunhadura")
	FName AimClip;

	/** Mão direita em relação ao peito, nos eixos da malha (frente em +Y). Zero: só a animação. */
	UPROPERTY(EditAnywhere, Category = "Empunhadura|Guarda", meta = (Units = "cm"))
	FVector GuardHand = FVector::ZeroVector;

	/** Direção da lâmina, nos eixos da malha. */
	UPROPERTY(EditAnywhere, Category = "Empunhadura|Guarda", meta = (Adimensional))
	FVector GuardBlade = FVector::ZeroVector;

	/** Direção do fio, nos eixos da malha. */
	UPROPERTY(EditAnywhere, Category = "Empunhadura|Guarda", meta = (Adimensional))
	FVector GuardEdge = FVector::ZeroVector;

	/** Giro do tronco. */
	UPROPERTY(EditAnywhere, Category = "Empunhadura|Guarda", meta = (Units = "deg", Rad, Giro))
	float GuardTwist = 0.0f;

	/** A mão esquerda segura o cabo na guarda. */
	UPROPERTY(EditAnywhere, Category = "Empunhadura|Guarda")
	bool bGuardTwoHands = false;

	UPROPERTY(EditAnywhere, Category = "Golpes")
	TArray<FMindAttack> Combo;

	UPROPERTY(EditAnywhere, Category = "Golpes")
	TOptional<FMindAttack> Starter;

	bool IsStarter(const FMindAttack& Attack) const { return Starter.IsSet() && Starter->Id == Attack.Id; }
	/** O golpe que fecha o combo. */
	bool IsComboEnd(const FMindAttack& Attack) const { return !Combo.IsEmpty() && Combo.Last().Id == Attack.Id; }

	UPROPERTY(EditAnywhere, Category = "Golpes")
	TOptional<FMindAttack> Launcher;

	UPROPERTY(EditAnywhere, Category = "Golpes")
	TOptional<FMindAttack> Spin;

	UPROPERTY(EditAnywhere, Category = "Golpes")
	TOptional<FMindAttack> Wave;

	/** Focos do mago: as quatro magias, na ordem 1, 2, 3, Q. */
	UPROPERTY(EditAnywhere, Category = "Golpes")
	TArray<FMindAttack> Skills;

	/** Focos do mago: magia do botão secundário, ao segurar. */
	UPROPERTY(EditAnywhere, Category = "Golpes")
	TOptional<FMindAttack> Channel;

	UPROPERTY(EditAnywhere, Category = "Som")
	FName SwingSfx;

	UPROPERTY(EditAnywhere, Category = "Som")
	FName HitSfx;
};
