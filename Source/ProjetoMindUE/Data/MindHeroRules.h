#pragma once

#include "Data/MindTypes.h"
#include "MindHeroRules.generated.h"

/** Regras do personagem, da câmera e da aparência. Um struct por script da Godot. */

/** Uma classe jogável. */
USTRUCT()
struct FMindHeroClassRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Classe")
	int32 Hp = 0;

	UPROPERTY(EditAnywhere, Category = "Classe")
	FText Name;

	/** Opção que guarda a última arma escolhida desta classe. */
	UPROPERTY(EditAnywhere, Category = "Classe")
	FName Setting;

	UPROPERTY(EditAnywhere, Category = "Classe", meta = (MultiLine = "true"))
	FText Text;

	/** Arma inicial. */
	UPROPERTY(EditAnywhere, Category = "Classe")
	FName Weapon;
};

/** scripts/player/player.gd */
USTRUCT()
struct FMindPlayerRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Jogador")
	TMap<EMindHeroClass, FMindHeroClassRules> Classes;

	/** A esquiva ainda protege por este tempo depois de parar. */
	UPROPERTY(EditAnywhere, Category = "Jogador", meta = (Units = "s"))
	float DodgeGrace = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Jogador", meta = (Units = "cm"))
	float HeightCrouch = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Jogador", meta = (Units = "cm"))
	float HeightStand = 0.0f;

	/** Depois de caído por este tempo, a esquiva levanta o personagem. */
	UPROPERTY(EditAnywhere, Category = "Jogador", meta = (Units = "s"))
	float KnockCancel = 0.0f;

	/** Tempo no chão depois de um golpe forte. */
	UPROPERTY(EditAnywhere, Category = "Jogador", meta = (Units = "s"))
	float KnockTime = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Jogador")
	TArray<FName> Weapons;
};

/** scripts/player/camera_rig.gd */
USTRUCT()
struct FMindCameraRules
{
	GENERATED_BODY()

	/** Giro por ponto de movimento do mouse. */
	UPROPERTY(EditAnywhere, Category = "Câmera", meta = (Units = "deg", Rad))
	float MouseSens = 0.0f;

	/** Esfera que evita a câmera atravessar paredes. */
	UPROPERTY(EditAnywhere, Category = "Câmera", meta = (Units = "cm"))
	float Radius = 0.0f;

	/** Velocidade do analógico: X é a guinada, Y é a inclinação. */
	UPROPERTY(EditAnywhere, Category = "Câmera", meta = (Units = "deg/s", Rad))
	FVector2D StickSpeed = FVector2D::ZeroVector;
};

/** scripts/player/hero_animator.gd */
USTRUCT()
struct FMindAnimatorRules
{
	GENERATED_BODY()

	/** Velocidade natural de cada clipe de locomoção. */
	UPROPERTY(EditAnywhere, Category = "Animação", meta = (Unidade = "cm/s"))
	TMap<FName, float> Gait;
};

/** scripts/player/procedural_rig.gd */
USTRUCT()
struct FMindRigRules
{
	GENERATED_BODY()

	/** Fração do comprimento do braço que a mão pode alcançar. */
	UPROPERTY(EditAnywhere, Category = "Esqueleto", meta = (Adimensional))
	float ArmReach = 0.0f;

	/** Altura do osso do pé quando a sola toca o chão. */
	UPROPERTY(EditAnywhere, Category = "Esqueleto", meta = (Units = "cm"))
	float FootHeight = 0.0f;
};

USTRUCT()
struct FMindLookOption
{
	GENERATED_BODY()

	/** "true" e "false" nas peças que só ligam e desligam. */
	UPROPERTY(EditAnywhere, Category = "Aparência")
	FName Id;

	UPROPERTY(EditAnywhere, Category = "Aparência")
	FText Label;
};

USTRUCT()
struct FMindLookOptions
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Aparência", meta = (TitleProperty = "Label"))
	TArray<FMindLookOption> Options;
};

USTRUCT()
struct FMindLook
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Aparência")
	bool bBoots = false;

	UPROPERTY(EditAnywhere, Category = "Aparência")
	FName Chest;

	UPROPERTY(EditAnywhere, Category = "Aparência")
	bool bGloves = false;

	UPROPERTY(EditAnywhere, Category = "Aparência")
	FName Hair;

	UPROPERTY(EditAnywhere, Category = "Aparência")
	bool bHolster = false;

	UPROPERTY(EditAnywhere, Category = "Aparência")
	FName Legs;
};

/** scripts/player/hero_visual.gd */
USTRUCT()
struct FMindWardrobeRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Aparência")
	TMap<FName, FMindLookOptions> Catalog;

	UPROPERTY(EditAnywhere, Category = "Aparência")
	FMindLook DefaultLook;

	UPROPERTY(EditAnywhere, Category = "Aparência", meta = (Adimensional))
	float StaffScale = 0.0f;
};
