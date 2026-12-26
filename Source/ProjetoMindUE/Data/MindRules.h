#pragma once

#include "Data/MindCombatRules.h"
#include "Data/MindHeroRules.h"
#include "Data/MindPresentationRules.h"
#include "Engine/DataAsset.h"
#include "MindRules.generated.h"

/**
 * Todas as constantes do jogo original, agrupadas pelo script de onde vieram (`Json`).
 * Gerado de `Dados/constantes.json`: para mudar de vez, editar o JSON e importar.
 */
UCLASS()
class PROJETOMINDUE_API UMindRules : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Jogador", meta = (Json = "scripts/player/player.gd"))
	FMindPlayerRules Player;

	UPROPERTY(EditAnywhere, Category = "Jogador", meta = (Json = "scripts/player/camera_rig.gd"))
	FMindCameraRules Camera;

	UPROPERTY(EditAnywhere, Category = "Jogador", meta = (Json = "scripts/player/hero_animator.gd"))
	FMindAnimatorRules Animator;

	UPROPERTY(EditAnywhere, Category = "Jogador", meta = (Json = "scripts/player/procedural_rig.gd"))
	FMindRigRules Rig;

	UPROPERTY(EditAnywhere, Category = "Jogador", meta = (Json = "scripts/player/hero_visual.gd"))
	FMindWardrobeRules Wardrobe;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Json = "scripts/combat/combat.gd"))
	FMindCombatRules Combat;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Json = "scripts/combat/warrior.gd"))
	FMindWarriorRules Warrior;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Json = "scripts/combat/mage.gd"))
	FMindMageRules Mage;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Json = "scripts/combat/requiem.gd"))
	FMindRequiemRules Requiem;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Json = "scripts/combat/eclipse_mass.gd"))
	FMindEclipseRules Eclipse;

	UPROPERTY(EditAnywhere, Category = "Combate", meta = (Json = "scripts/combat/dummy.gd"))
	FMindDummyRules Dummy;

	UPROPERTY(EditAnywhere, Category = "Inimigos", meta = (Json = "scripts/enemies/enemy.gd"))
	FMindEnemyRules Enemy;

	UPROPERTY(EditAnywhere, Category = "Inimigos", meta = (Json = "scripts/enemies/flex.gd"))
	FMindFlexRules Flex;

	UPROPERTY(EditAnywhere, Category = "Inimigos", meta = (Json = "scripts/enemies/hexes.gd"))
	FMindHexRules Hexes;

	UPROPERTY(EditAnywhere, Category = "Hordas", meta = (Json = "scripts/horde/horde.gd"))
	FMindHordeRules Horde;

	UPROPERTY(EditAnywhere, Category = "Hordas", meta = (Json = "scripts/horde/portal.gd"))
	FMindPortalRules Portal;

	UPROPERTY(EditAnywhere, Category = "Estilo e som", meta = (Json = "scripts/core/game.gd"))
	FMindStyleRules Style;

	UPROPERTY(EditAnywhere, Category = "Estilo e som", meta = (Json = "scripts/core/conductor.gd"))
	FMindConductorRules Conductor;

	UPROPERTY(EditAnywhere, Category = "Estilo e som", meta = (Json = "scripts/core/sfx.gd"))
	FMindSoundRules Sound;

	UPROPERTY(EditAnywhere, Category = "Estilo e som", meta = (Json = "scripts/core/presentation.gd"))
	FMindPresentationRules Presentation;

	UPROPERTY(EditAnywhere, Category = "Efeitos", meta = (Json = "scripts/fx/fx.gd"))
	FMindFxRules Fx;

	UPROPERTY(EditAnywhere, Category = "Efeitos", meta = (Json = "scripts/fx/blade_trail.gd"))
	FMindBladeTrailRules BladeTrail;

	UPROPERTY(EditAnywhere, Category = "Efeitos", meta = (Json = "scripts/fx/spell_fx.gd"))
	FMindSpellFxRules SpellFx;

	UPROPERTY(EditAnywhere, Category = "Efeitos", meta = (Json = "scripts/world/world.gd"))
	FMindWeatherRules Weather;

	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Json = "scripts/core/settings.gd"))
	FMindSettingsRules Settings;

	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Json = "scripts/ui/ui_kit.gd"))
	FMindUiKitRules UiKit;

	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Json = "scripts/ui/hud.gd"))
	FMindHudRules Hud;

	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Json = "scripts/ui/world_overlay.gd"))
	FMindOverlayRules Overlay;

	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Json = "scripts/ui/gate_menu.gd"))
	FMindGateMenuRules GateMenu;

	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Json = "scripts/ui/setting_row.gd"))
	FMindSettingRowRules SettingRow;

	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Json = "scripts/ui/loading_screen.gd"))
	FMindLoadingRules Loading;

	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Json = "scripts/ui/credits_screen.gd"))
	FMindCreditsRules Credits;
};
