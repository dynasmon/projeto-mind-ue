#pragma once

#include "Data/MindTypes.h"
#include "Engine/DataAsset.h"
#include "MindEnemyData.generated.h"

/** Um ataque de inimigo: quando escolhe, como avisa, quando acerta e o que causa. */
USTRUCT()
struct FMindEnemyAttack
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Animação")
	FName Id;

	UPROPERTY(EditAnywhere, Category = "Animação")
	FName Clip;

	/** O clipe começa aqui. */
	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Json = "t_from", Units = "s"))
	float ClipFrom = 0.0f;

	/** Arma no alto (ou agachado, nos saltos): a preparação desacelera até parar aqui. */
	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Json = "t_peak", Units = "s"))
	float ClipPeak = 0.0f;

	/** Instante do clipe em que a arma acerta. */
	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Json = "t_hit", Units = "s"))
	float ClipHit = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Json = "t_to", Units = "s"))
	float ClipTo = 0.0f;

	/** Aviso até o impacto. */
	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Units = "s"))
	float Windup = 0.0f;

	/** Parado depois do impacto: a brecha do jogador. */
	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Units = "s"))
	float Recover = 0.0f;

	/** Do centro do inimigo ao jogador. */
	UPROPERTY(EditAnywhere, Category = "Escolha", meta = (Units = "cm"))
	float MinRange = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Escolha", meta = (Units = "cm"))
	float MaxRange = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Escolha", meta = (Units = "s"))
	float Cooldown = 0.0f;

	/** Chance relativa entre os ataques disponíveis. */
	UPROPERTY(EditAnywhere, Category = "Escolha", meta = (Adimensional))
	float Weight = 0.0f;

	/** Usa a cota de ataques à distância. */
	UPROPERTY(EditAnywhere, Category = "Escolha")
	bool bRanged = false;

	UPROPERTY(EditAnywhere, Category = "Impacto")
	int32 Damage = 0;

	/** `Heavy` derruba o jogador. */
	UPROPERTY(EditAnywhere, Category = "Impacto")
	EMindHitKind Kind = EMindHitKind::Normal;

	UPROPERTY(EditAnywhere, Category = "Impacto", meta = (Units = "cm"))
	float Reach = 0.0f;

	/** Meio ângulo; 180 acerta em volta toda. */
	UPROPERTY(EditAnywhere, Category = "Impacto", meta = (Units = "deg"))
	float Arc = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Impacto", meta = (Units = "cm/s"))
	float Push = 0.0f;

	/** Avanço até o impacto. */
	UPROPERTY(EditAnywhere, Category = "Impacto", meta = (Units = "cm"))
	float Lunge = 0.0f;

	/** Saltos: instante do clipe em que os pés deixam o chão. Zero: passo durante a queda da arma. */
	UPROPERTY(EditAnywhere, Category = "Impacto", meta = (Units = "s"))
	float LungeFrom = 0.0f;

	/** Saltos: instante do clipe em que os pés tocam o chão. */
	UPROPERTY(EditAnywhere, Category = "Impacto", meta = (Units = "s"))
	float LungeTo = 0.0f;

	/** Quanto o tronco sobe para a ponta da arma achar o peito do jogador. */
	UPROPERTY(EditAnywhere, Category = "Impacto", meta = (Units = "deg"))
	float AimUp = 0.0f;

	/** Raio da pancada no chão. Zero: golpe em arco. */
	UPROPERTY(EditAnywhere, Category = "Impacto", meta = (Units = "cm"))
	float Area = 0.0f;

	/** Distância do centro da pancada, à frente. */
	UPROPERTY(EditAnywhere, Category = "Impacto", meta = (Units = "cm"))
	float AreaAt = 0.0f;

	/** Outros impactos no mesmo clipe, em segundos do clipe. */
	UPROPERTY(EditAnywhere, Category = "Impacto", meta = (Unidade = "s"))
	TArray<float> ExtraHits;

	UPROPERTY(EditAnywhere, Category = "Impacto")
	EMindProjectile Projectile = EMindProjectile::None;

	/** Goblins chamados pelo rugido. */
	UPROPERTY(EditAnywhere, Category = "Impacto")
	int32 Summon = 0;

	/** Não é interrompido por golpes. */
	UPROPERTY(EditAnywhere, Category = "Impacto")
	bool bArmor = false;

	/** Anel rasteiro que dá para pular. */
	UPROPERTY(EditAnywhere, Category = "Impacto")
	bool bShockwave = false;
};

/** Uma classe de inimigo. Gerado de `Dados/inimigos.json`: para mudar de vez, editar o JSON e importar. */
UCLASS()
class PROJETOMINDUE_API UMindEnemyData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId(TEXT("MindEnemy"), Id); }

	/** Os orks: passo pesado, voz grossa e corpo que não passa em qualquer vão. */
	bool IsBig() const { return Tall > 180.0f; }
	/** "Goblin Ladino" */
	FString GetTitle() const { return FString::Printf(TEXT("%s %s"), *DisplayName.ToString(), *Role.ToString()); }
	/** Catálogo onde estão a malha e os clipes. */
	FName GetCatalogId() const { return Anims == TEXT("orc_anims") ? TEXT("Ork") : TEXT("Goblin"); }

	UPROPERTY(EditAnywhere, Category = "Inimigo")
	FName Id;

	/** "Goblin" */
	UPROPERTY(EditAnywhere, Category = "Inimigo")
	FText DisplayName;

	/** "Ladino" */
	UPROPERTY(EditAnywhere, Category = "Inimigo")
	FText Role;

	/** 0 fraco a 3 chefe: cor do nome sobre a cabeça. */
	UPROPERTY(EditAnywhere, Category = "Inimigo")
	int32 Threat = 0;

	UPROPERTY(EditAnywhere, Category = "Modelo")
	FName Model;

	UPROPERTY(EditAnywhere, Category = "Modelo")
	FName Anims;

	UPROPERTY(EditAnywhere, Category = "Modelo", meta = (Adimensional))
	float Scale = 0.0f;

	/** Quanto a sola fica abaixo da origem do modelo, sem escala. */
	UPROPERTY(EditAnywhere, Category = "Modelo", meta = (Units = "cm"))
	float Sole = 0.0f;

	/** Ponta da arma da mão direita, no espaço do osso `weapon_r`. */
	UPROPERTY(EditAnywhere, Category = "Modelo", meta = (Units = "cm"))
	FVector TipR = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Modelo", meta = (Units = "cm"))
	FVector TipL = FVector::ZeroVector;

	/** Multiplica a cor da pele. */
	UPROPERTY(EditAnywhere, Category = "Modelo")
	FLinearColor Tint = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Modelo", meta = (Adimensional))
	float Paint = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Modelo")
	FLinearColor PaintColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Modelo")
	FLinearColor EyeColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Corpo")
	int32 MaxHp = 0;

	UPROPERTY(EditAnywhere, Category = "Corpo", meta = (Units = "cm"))
	float Radius = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Corpo", meta = (Units = "cm"))
	float Tall = 0.0f;

	/** Da linha do centro à superfície. */
	UPROPERTY(EditAnywhere, Category = "Corpo", meta = (Units = "cm"))
	float Girth = 0.0f;

	/** Quanto sente empurrões e lançamentos: 1 leve, 0 imóvel. */
	UPROPERTY(EditAnywhere, Category = "Corpo", meta = (Adimensional))
	float Weight = 0.0f;

	/** Dano acumulado que interrompe. */
	UPROPERTY(EditAnywhere, Category = "Corpo", meta = (Adimensional))
	float Poise = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Corpo", meta = (Units = "s"))
	float StaggerTime = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Movimento", meta = (Units = "cm/s"))
	float Speed = 0.0f;

	/** k da resposta exponencial: v = lerp(v, alvo, 1 - exp(-k dt)). */
	UPROPERTY(EditAnywhere, Category = "Movimento", meta = (Adimensional))
	float Accel = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Movimento", meta = (Units = "deg/s", Rad))
	float TurnRate = 0.0f;

	/** Distância que tenta manter do jogador. */
	UPROPERTY(EditAnywhere, Category = "Movimento", meta = (Units = "cm"))
	float KeepMin = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Movimento", meta = (Units = "cm"))
	float KeepMax = 0.0f;

	/** Onde ronda enquanto espera a vez de atacar. */
	UPROPERTY(EditAnywhere, Category = "Movimento", meta = (Units = "cm"))
	float WaitRadius = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Movimento")
	FName IdleClip;

	UPROPERTY(EditAnywhere, Category = "Movimento")
	FName WalkClip;

	/** Velocidade natural do clipe, já na escala do modelo. */
	UPROPERTY(EditAnywhere, Category = "Movimento", meta = (Units = "cm/s"))
	float WalkSpeed = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Movimento")
	FName RunClip;

	UPROPERTY(EditAnywhere, Category = "Movimento", meta = (Units = "cm/s"))
	float RunSpeed = 0.0f;

	/** Quando o jogador cai. */
	UPROPERTY(EditAnywhere, Category = "Movimento")
	FName CheerClip;

	UPROPERTY(EditAnywhere, Category = "Combate")
	TArray<FMindEnemyAttack> Attacks;

	/** Pausa entre ataques. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Units = "s"))
	FFloatInterval Patience = FFloatInterval(0.0f, 0.0f);

	/** Chance de saltar para trás quando o jogador ataca perto. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Adimensional))
	float Evade = 0.0f;

	/** Fração da vida em que entra em fúria. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Adimensional))
	float EnrageAt = 0.0f;

	/** Quanto ocupa do orçamento da horda. */
	UPROPERTY(EditAnywhere, Category = "Hordas")
	int32 Cost = 0;

	/** Vida que a essência devolve. */
	UPROPERTY(EditAnywhere, Category = "Hordas", meta = (Adimensional))
	float Essence = 0.0f;

	/** Prefixo das vozes: `<voz>_atk`, `_hurt`, `_die`, `_spot`. */
	UPROPERTY(EditAnywhere, Category = "Som")
	FName Voice;

	UPROPERTY(EditAnywhere, Category = "Som")
	FName Step;
};
