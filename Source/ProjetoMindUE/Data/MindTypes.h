#pragma once

#include "CoreMinimal.h"
#include "MindTypes.generated.h"

/**
 * Tipos usados por vários Data Assets. `Json` é o nome que o valor tem em `Dados/*.json`.
 * As enumerações repetem nomes e números da Godot, e o teste `ProjetoMind.Dados.Enumeracoes` confere.
 */

/** Tipo de acerto: decide a reação do alvo, a cor do efeito e o tamanho do número. */
UENUM()
enum class EMindHitKind : uint8
{
	Normal UMETA(Json = ""),
	Heavy UMETA(Json = "heavy"),
	Starter UMETA(Json = "starter"),
	Gun UMETA(Json = "gun"),
	Tick UMETA(Json = "tick")
};

UENUM()
enum class EMindHeroClass : uint8
{
	Warrior UMETA(Json = "guerreiro"),
	Mage UMETA(Json = "mago")
};

UENUM()
enum class EMindProjectile : uint8
{
	None UMETA(Json = ""),
	Orb UMETA(Json = "orbe"),
	Plague UMETA(Json = "praga")
};

UENUM()
enum class EMindGameState : uint8 { Loading, Menu, Playing, Paused, Inventory, Result };

UENUM()
enum class EMindGameMode : uint8 { Horde, Training };

UENUM()
enum class EMindPlayerState : uint8 { Ground, Crouch, Air, Dash, Latch };

/** Atrás do herói; o arsenal, com ele de frente à esquerda do painel; e a primeira tela, com a catedral à direita. */
UENUM()
enum class EMindCameraMode : uint8 { Follow, Showcase, Menu };

UENUM()
enum class EMindEnemyState : uint8 { Off, Emerge, Hunt, Attack, Stagger, Air, Down, Rise, Dead };

UENUM()
enum class EMindHordePhase : uint8 { Off, Breath, Fight, Over };

/** Uma linha das telas: chave, lista, controle deslizante ou tecla. */
UENUM()
enum class EMindSettingKind : uint8 { Toggle, Choice, Slider, Bind };

/** Peças de roupa. Os números são os bits do sufixo `__hN` das malhas do corpo. */
UENUM(meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class EMindGarment : uint8
{
	None = 0 UMETA(Hidden),
	Shirt = 1,
	Terno = 2,
	Coat = 4,
	Trousers = 8,
	Boots = 16,
	Gloves = 32
};
ENUM_CLASS_FLAGS(EMindGarment)
