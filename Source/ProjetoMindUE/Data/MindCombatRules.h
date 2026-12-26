#pragma once

#include "Data/MindTypes.h"
#include "MindCombatRules.generated.h"

/** Regras de combate, inimigos e hordas. Um struct por script da Godot, indicado em cada comentário. */

/** scripts/combat/combat.gd */
USTRUCT()
struct FMindCombatRules
{
	GENERATED_BODY()

	/** Tempo sem acertar até o combo cair. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Units = "s"))
	float ComboWindow = 0.0f;

	/** Cada ponto de dano rende isto em pontos de especial, vezes o bônus de estilo. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Adimensional))
	float PointsPerDamage = 0.0f;

	/** Botões das habilidades, na ordem 1, 2, 3, Q. */
	UPROPERTY(EditAnywhere, Category = "Combate")
	TArray<FName> Slots;

	/** Pontos que a habilidade especial consome. */
	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Adimensional))
	float SpecialCost = 0.0f;
};

/** scripts/combat/dummy.gd: boneco de treino */
USTRUCT()
struct FMindDummyRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Boneco", meta = (Unidade = "cm/s2"))
	float LiftGravity = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Boneco", meta = (Units = "cm"))
	float Radius = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Boneco", meta = (Units = "s"))
	float Respawn = 0.0f;

	/** O poste encaixa na base de pedra a esta altura. */
	UPROPERTY(EditAnywhere, Category = "Boneco", meta = (Units = "cm"))
	float SocketHeight = 0.0f;
};

/** Nome e ícone de uma habilidade especial. */
USTRUCT()
struct FMindSpecial
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Especial")
	FName Icon;

	UPROPERTY(EditAnywhere, Category = "Especial")
	FText Name;
};

/** scripts/combat/warrior.gd */
USTRUCT()
struct FMindWarriorRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Guerreiro", meta = (Units = "s"))
	float ComboReset = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Guerreiro")
	TMap<FName, FText> Names;

	/** Folga da mira das pistolas, somada ao raio do alvo. */
	UPROPERTY(EditAnywhere, Category = "Guerreiro", meta = (Units = "cm"))
	float PistolAssist = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Guerreiro", meta = (Units = "s"))
	float PistolCooldown = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Guerreiro")
	int32 PistolDamage = 0;

	UPROPERTY(EditAnywhere, Category = "Guerreiro", meta = (Units = "cm"))
	float PistolRange = 0.0f;

	/** Um clique durante o golpe entra na fila se faltar mais do que isto. */
	UPROPERTY(EditAnywhere, Category = "Guerreiro", meta = (Units = "s"))
	float QueueThreshold = 0.0f;

	/** Recarga de cada habilidade. */
	UPROPERTY(EditAnywhere, Category = "Guerreiro", meta = (Unidade = "s"))
	TMap<FName, float> Skills;

	UPROPERTY(EditAnywhere, Category = "Guerreiro")
	FMindSpecial Special;
};

/** scripts/combat/mage.gd */
USTRUCT()
struct FMindMageRules
{
	GENERATED_BODY()

	/** Folga da mira das magias, somada ao raio do alvo. */
	UPROPERTY(EditAnywhere, Category = "Mago", meta = (Units = "cm"))
	float AimAssist = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Mago", meta = (Units = "s"))
	float ComboReset = 0.0f;

	/** O anel devolve esta fração do dano como vida. */
	UPROPERTY(EditAnywhere, Category = "Mago", meta = (Adimensional))
	float Lifesteal = 0.0f;

	/** No máximo esta vida por segundo. */
	UPROPERTY(EditAnywhere, Category = "Mago", meta = (Adimensional))
	float LifestealCap = 0.0f;

	/** As luas em órbita seguram esta fração de cada golpe. */
	UPROPERTY(EditAnywhere, Category = "Mago", meta = (Adimensional))
	float MoonGuard = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Mago", meta = (Units = "s"))
	float QueueThreshold = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Mago")
	FMindSpecial Special;
};

/** scripts/combat/requiem.gd: especial do guerreiro. Os tempos contam do início do especial. */
USTRUCT()
struct FMindRequiemRules
{
	GENERATED_BODY()

	/** Golpe final. */
	UPROPERTY(EditAnywhere, Category = "Réquiem", meta = (Units = "s"))
	float Click = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Réquiem", meta = (Units = "s"))
	float CutsEnd = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Réquiem", meta = (Units = "s"))
	float End = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Réquiem")
	int32 FinalDamage = 0;

	UPROPERTY(EditAnywhere, Category = "Réquiem", meta = (Units = "cm"))
	float Reach = 0.0f;

	/** A única cor visível durante o especial. */
	UPROPERTY(EditAnywhere, Category = "Réquiem")
	FLinearColor Red = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Réquiem")
	int32 Slashes = 0;

	UPROPERTY(EditAnywhere, Category = "Réquiem")
	int32 SlashDamage = 0;

	UPROPERTY(EditAnywhere, Category = "Réquiem", meta = (Units = "s"))
	float Vanish = 0.0f;
};

USTRUCT()
struct FMindEclipseRing
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Eclipse", meta = (Units = "cm"))
	float Radius = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Eclipse")
	int32 Pinnacles = 0;

	UPROPERTY(EditAnywhere, Category = "Eclipse", meta = (Units = "s"))
	float Time = 0.0f;
};

/** scripts/combat/eclipse_mass.gd: especial do mago. Os tempos contam do início do especial. */
USTRUCT()
struct FMindEclipseRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Eclipse", meta = (Units = "s"))
	float End = 0.0f;

	/** Golpe final. */
	UPROPERTY(EditAnywhere, Category = "Eclipse", meta = (Units = "s"))
	float Fall = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Eclipse")
	int32 FinalDamage = 0;

	/** Altura a que o mago sobe. */
	UPROPERTY(EditAnywhere, Category = "Eclipse", meta = (Units = "cm"))
	float Height = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Eclipse", meta = (Units = "s"))
	float PullFrom = 0.0f;

	/** Dano de cada puxão. */
	UPROPERTY(EditAnywhere, Category = "Eclipse")
	int32 PullTick = 0;

	UPROPERTY(EditAnywhere, Category = "Eclipse", meta = (Units = "cm"))
	float Reach = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Eclipse")
	TArray<FMindEclipseRing> Rings;

	UPROPERTY(EditAnywhere, Category = "Eclipse")
	int32 RingDamage = 0;
};

/** scripts/enemies/enemy.gd: o que vale para todas as classes */
USTRUCT()
struct FMindEnemyRules
{
	GENERATED_BODY()

	/** Abaixo desta altura saiu do mapa e volta por um portal. */
	UPROPERTY(EditAnywhere, Category = "Inimigos", meta = (Units = "cm"))
	float Abyss = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Inimigos", meta = (Units = "s"))
	float Dissolve = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Inimigos", meta = (Unidade = "cm/s2"))
	float LiftGravity = 0.0f;

	/** Cor do nome, por nível de ameaça. */
	UPROPERTY(EditAnywhere, Category = "Inimigos")
	TArray<FLinearColor> Threat;

	/** Segurou a vez de atacar por este tempo sem alcançar: passa adiante. */
	UPROPERTY(EditAnywhere, Category = "Inimigos", meta = (Units = "s"))
	float TokenPatience = 0.0f;
};

USTRUCT()
struct FMindBoneWeight
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Osso")
	FName Bone;

	UPROPERTY(EditAnywhere, Category = "Osso", meta = (Adimensional))
	float Weight = 0.0f;
};

/** scripts/enemies/flex.gd: o tronco cede aos golpes e segue o jogador com o olhar */
USTRUCT()
struct FMindFlexRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Flexão")
	TArray<FMindBoneWeight> Bones;

	/** Parte da inclinação que cabe a cada osso, na ordem de `Bones`. */
	UPROPERTY(EditAnywhere, Category = "Flexão", meta = (Adimensional))
	TArray<float> Lean;

	/** Parte do olhar que cabe a cada osso, na ordem de `Bones`. */
	UPROPERTY(EditAnywhere, Category = "Flexão", meta = (Adimensional))
	TArray<float> Look;
};

/** scripts/enemies/hexes.gd: projéteis do xamã */
USTRUCT()
struct FMindHexRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Feitiços", meta = (Units = "s"))
	float OrbLife = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Feitiços", meta = (Units = "cm/s"))
	float OrbSpeed = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Feitiços", meta = (Units = "s"))
	float PlagueDelay = 0.0f;
};

/** Ataques simultâneos permitidos por dificuldade. */
USTRUCT()
struct FMindAttackQueue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Dificuldade")
	int32 Melee = 0;

	UPROPERTY(EditAnywhere, Category = "Dificuldade")
	int32 Ranged = 0;
};

USTRUCT()
struct FMindDifficulty
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Dificuldade")
	FName Id;

	UPROPERTY(EditAnywhere, Category = "Dificuldade")
	FText Name;

	/** Letra do portão. */
	UPROPERTY(EditAnywhere, Category = "Dificuldade")
	FName Rank;

	UPROPERTY(EditAnywhere, Category = "Dificuldade", meta = (MultiLine = "true"))
	FText Text;

	UPROPERTY(EditAnywhere, Category = "Dificuldade")
	FLinearColor Color = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Dificuldade")
	int32 Waves = 0;

	/** Inimigos vivos ao mesmo tempo. */
	UPROPERTY(EditAnywhere, Category = "Dificuldade")
	int32 Alive = 0;

	UPROPERTY(EditAnywhere, Category = "Dificuldade")
	FMindAttackQueue Queue;

	/** Tempo de referência para a nota. */
	UPROPERTY(EditAnywhere, Category = "Dificuldade", meta = (Units = "s"))
	float Par = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Dificuldade", meta = (Adimensional))
	float Count = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Dificuldade", meta = (Adimensional))
	float Hp = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Dificuldade", meta = (Adimensional))
	float Damage = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Dificuldade", meta = (Adimensional))
	float Speed = 0.0f;

	/** Fração da vida devolvida entre ondas. */
	UPROPERTY(EditAnywhere, Category = "Dificuldade", meta = (Adimensional))
	float Heal = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Dificuldade", meta = (Adimensional))
	float Essence = 0.0f;
};

/** Onde um portal se abre e para onde os inimigos saem. */
USTRUCT()
struct FMindGate
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Portal", meta = (Units = "cm"))
	FVector Position = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Portal", meta = (Adimensional))
	FVector Facing = FVector::ZeroVector;
};

/** scripts/horde/horde.gd */
USTRUCT()
struct FMindHordeRules
{
	GENERATED_BODY()

	/** Pausa entre ondas. */
	UPROPERTY(EditAnywhere, Category = "Hordas", meta = (Units = "s"))
	float Breath = 0.0f;

	/** Classes de inimigo, na ordem em que estreiam. */
	UPROPERTY(EditAnywhere, Category = "Hordas")
	TArray<FName> Classes;

	UPROPERTY(EditAnywhere, Category = "Hordas", meta = (Units = "s"))
	float FirstBreath = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Hordas")
	TArray<FMindGate> Gates;

	/** Dificuldades, da mais leve à mais pesada. */
	UPROPERTY(EditAnywhere, Category = "Hordas", meta = (TitleProperty = "Name"))
	TArray<FMindDifficulty> Ranks;
};

/** scripts/horde/portal.gd */
USTRUCT()
struct FMindPortalRules
{
	GENERATED_BODY()

	/** Quanto o arco afunda quando fechado. */
	UPROPERTY(EditAnywhere, Category = "Portal", meta = (Units = "cm"))
	float Depth = 0.0f;

	/** Meia largura do vão, igual à da malha. */
	UPROPERTY(EditAnywhere, Category = "Portal", meta = (Units = "cm"))
	float Half = 0.0f;

	/** Tempo até o arco ficar de pé. */
	UPROPERTY(EditAnywhere, Category = "Portal", meta = (Units = "s"))
	float Rise = 0.0f;

	/** Altura em que o arco começa a curvar. */
	UPROPERTY(EditAnywhere, Category = "Portal", meta = (Units = "cm"))
	float Spring = 0.0f;

	/** Tempo até o vórtice se abrir. */
	UPROPERTY(EditAnywhere, Category = "Portal", meta = (Units = "s"))
	float Tear = 0.0f;
};
