#pragma once

#include "Data/MindTypes.h"
#include "MindPresentationRules.generated.h"

/** Números de som, música, efeitos, opções e interface. Um struct por script da Godot. */

USTRUCT()
struct FMindTask
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Lição")
	FName Id;

	UPROPERTY(EditAnywhere, Category = "Lição")
	FText Text;
};

USTRUCT()
struct FMindTaskList
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Lição", meta = (TitleProperty = "Text"))
	TArray<FMindTask> Tasks;
};

/** scripts/core/game.gd: estilo, pausa de impacto e lições do treino */
USTRUCT()
struct FMindStyleRules
{
	GENERATED_BODY()

	/** Acertos do combo que garantem cada nível de estilo. */
	UPROPERTY(EditAnywhere, Category = "Estilo")
	TArray<int32> HitsFor;

	UPROPERTY(EditAnywhere, Category = "Estilo")
	TArray<FString> Ranks;

	UPROPERTY(EditAnywhere, Category = "Estilo")
	TArray<FLinearColor> RankColors;

	UPROPERTY(EditAnywhere, Category = "Estilo")
	TArray<FText> RankWords;

	/** Teto da pausa de impacto, em tempo real. */
	UPROPERTY(EditAnywhere, Category = "Estilo", meta = (Units = "s"))
	float StopMax = 0.0f;

	/** Velocidade do tempo durante a pausa de impacto. */
	UPROPERTY(EditAnywhere, Category = "Estilo", meta = (Adimensional))
	float StopScale = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Estilo")
	TMap<EMindHeroClass, FMindTaskList> Tasks;
};

/** scripts/core/conductor.gd: música de luta em camadas */
USTRUCT()
struct FMindConductorRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Música", meta = (Units = "s"))
	float Bar = 0.0f;

	/** 0,4 s = 150 batidas por minuto. */
	UPROPERTY(EditAnywhere, Category = "Música", meta = (Units = "s"))
	float Beat = 0.0f;

	/** A descida começa no compasso e ocupa ele inteiro. */
	UPROPERTY(EditAnywhere, Category = "Música", meta = (Units = "s"))
	float Fall = 0.0f;

	/** Depois de subir, segura por este tempo. */
	UPROPERTY(EditAnywhere, Category = "Música", meta = (Units = "s"))
	float Hold = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Música")
	int32 Levels = 0;

	/** O combate precisa esfriar por este tempo antes da descida. */
	UPROPERTY(EditAnywhere, Category = "Música", meta = (Units = "s"))
	float Patience = 0.0f;

	/** A subida termina exatamente na batida. */
	UPROPERTY(EditAnywhere, Category = "Música", meta = (Units = "s"))
	float Rise = 0.0f;
};

/** Um som do banco: a ordem dos campos é a da lista no JSON. */
USTRUCT()
struct FMindSound
{
	GENERATED_BODY()

	/** Arquivos diferentes para o mesmo som. */
	UPROPERTY(EditAnywhere, Category = "Som")
	int32 Variations = 0;

	UPROPERTY(EditAnywhere, Category = "Som", meta = (Units = "dB"))
	float Volume = 0.0f;

	/** Variação aleatória de tom, para mais e para menos. */
	UPROPERTY(EditAnywhere, Category = "Som", meta = (Adimensional))
	float PitchVariation = 0.0f;

	/** Quantos podem tocar juntos. */
	UPROPERTY(EditAnywhere, Category = "Som")
	int32 Voices = 0;

	UPROPERTY(EditAnywhere, Category = "Som", meta = (Units = "s"))
	float MinInterval = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Som")
	FName Bus;
};

/** scripts/core/sfx.gd */
USTRUCT()
struct FMindSoundRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Som")
	TMap<FName, FMindSound> Bank;

	/** Volume das músicas que não ficam em 0 dB. */
	UPROPERTY(EditAnywhere, Category = "Som", meta = (Unidade = "dB"))
	TMap<FName, float> Music;
};

/** scripts/core/presentation.gd: o som e o tremor de cada magia */
USTRUCT()
struct FMindPresentationRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Apresentação")
	TMap<FName, FName> SpellSfx;

	UPROPERTY(EditAnywhere, Category = "Apresentação", meta = (Adimensional))
	TMap<FName, float> SpellShake;
};

/** scripts/fx/fx.gd */
USTRUCT()
struct FMindFxRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Efeitos")
	TMap<EMindHitKind, FLinearColor> Colors;
};

/** scripts/fx/blade_trail.gd */
USTRUCT()
struct FMindBladeTrailRules
{
	GENERATED_BODY()

	/** Colunas do rastro, da ponta (0) à base (1) da lâmina. */
	UPROPERTY(EditAnywhere, Category = "Efeitos", meta = (Adimensional))
	TArray<float> Columns;

	UPROPERTY(EditAnywhere, Category = "Efeitos", meta = (Units = "s"))
	float Life = 0.0f;

	/** Amostras mais próximas que isto viram uma só. */
	UPROPERTY(EditAnywhere, Category = "Efeitos", meta = (Units = "cm"))
	float MinStep = 0.0f;
};

/** Receita de um emissor de partículas da Godot, para refazer em Niagara. */
USTRUCT()
struct FMindEmitter
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "n"))
	int32 Count = 0;

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Units = "s"))
	float Life = 0.0f;

	/** Fração que sai de uma vez. */
	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Adimensional))
	float Burst = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "mat"))
	FName Material;

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Opcional))
	FName Mesh;

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "dir", Adimensional))
	FVector Direction = FVector::ZeroVector;

	/** Meio ângulo do cone de saída. */
	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Units = "deg"))
	float Spread = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "v", Units = "cm/s"))
	FFloatInterval Speed = FFloatInterval(0.0f, 0.0f);

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "g", Unidade = "cm/s2"))
	FVector Gravity = FVector::ZeroVector;

	/** Aceleração na direção do centro (negativa puxa). */
	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "radial", Unidade = "cm/s2", Opcional))
	float RadialAccel = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "damp", Unidade = "cm/s2", Opcional))
	float Damping = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "turb", Adimensional, Opcional))
	float Turbulence = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "spin", Units = "deg/s", Opcional))
	float SpinRate = 0.0f;

	/** Raio da esfera de onde as partículas saem. */
	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "shape", Units = "cm", Opcional))
	float SphereRadius = 0.0f;

	/** Raio da casca de onde as partículas saem, no lugar da esfera cheia. */
	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "ring", Units = "cm", Opcional))
	float ShellRadius = 0.0f;

	/** Largura e altura do sprite. */
	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Units = "cm", Opcional))
	FVector2D Size = FVector2D::ZeroVector;

	/** Escala no nascimento e no fim da vida. */
	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Json = "scale", Adimensional, Opcional))
	FVector2D ScaleOverLife = FVector2D(1.0, 1.0);

	/** Alinha à velocidade. */
	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Opcional))
	bool bAlign = false;

	/** A malha aponta para onde voa. */
	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Opcional))
	bool bFace = false;

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Opcional))
	bool bShrink = false;

	UPROPERTY(EditAnywhere, Category = "Partículas", meta = (Opcional))
	bool bTumble = false;
};

/** scripts/fx/spell_fx.gd */
USTRUCT()
struct FMindSpellFxRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Magias")
	FLinearColor Moon = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Magias")
	FLinearColor Blood = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Magias")
	FLinearColor Storm = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Magias")
	FLinearColor Hex = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Magias")
	FLinearColor Shade = FLinearColor::White;

	/** Escala da caveira lançada pelo xamã. */
	UPROPERTY(EditAnywhere, Category = "Magias", meta = (Adimensional))
	float Skull = 0.0f;

	/** Efeitos feitos só de material, sem partículas. */
	UPROPERTY(EditAnywhere, Category = "Magias")
	TArray<FName> Pure;

	UPROPERTY(EditAnywhere, Category = "Magias", meta = (Json = "emit"))
	TMap<FName, FMindEmitter> Emitters;
};

/** scripts/world/world.gd */
USTRUCT()
struct FMindWeatherRules
{
	GENERATED_BODY()

	/** Gotas na qualidade máxima. */
	UPROPERTY(EditAnywhere, Category = "Clima")
	int32 RainMax = 0;

	UPROPERTY(EditAnywhere, Category = "Clima")
	int32 SplashMax = 0;
};

/** Valor inicial de cada opção. As chaves `audio/master` viram `AudioMaster`. */
USTRUCT()
struct FMindSettingsDefaults
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Opções|Som", meta = (Adimensional))
	float AudioMaster = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Opções|Som", meta = (Adimensional))
	float AudioMusic = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Opções|Som", meta = (Adimensional))
	float AudioSfx = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Opções|Som", meta = (Adimensional))
	float AudioAmbience = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Opções|Jogo")
	bool bGameAimAssist = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Jogo")
	bool bGameBlood = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Jogo")
	bool bGameDamageNumbers = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Jogo")
	bool bGameFlashes = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Jogo")
	bool bGameHitstop = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Jogo")
	bool bGameScreenFx = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Jogo", meta = (Adimensional))
	float GameShake = 0.0f;

	/** Mostra as lições no treino. */
	UPROPERTY(EditAnywhere, Category = "Opções|Jogo")
	bool bGameTraining = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Hordas")
	int32 HordeDifficulty = 0;

	UPROPERTY(EditAnywhere, Category = "Opções|Hordas")
	FString HordeRecord0;

	UPROPERTY(EditAnywhere, Category = "Opções|Hordas")
	FString HordeRecord1;

	UPROPERTY(EditAnywhere, Category = "Opções|Hordas")
	FString HordeRecord2;

	UPROPERTY(EditAnywhere, Category = "Opções|Hordas")
	FString HordeRecord3;

	UPROPERTY(EditAnywhere, Category = "Opções|Controles")
	bool bInputInvertY = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Controles", meta = (Adimensional))
	float InputSensitivity = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Opções|Controles")
	bool bInputVibration = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Personagem")
	EMindHeroClass PlayerClass = EMindHeroClass::Warrior;

	UPROPERTY(EditAnywhere, Category = "Opções|Personagem")
	FName PlayerWeapon;

	UPROPERTY(EditAnywhere, Category = "Opções|Personagem")
	FName PlayerFocus;

	UPROPERTY(EditAnywhere, Category = "Opções|Personagem")
	FName PlayerHair;

	UPROPERTY(EditAnywhere, Category = "Opções|Personagem")
	FName PlayerChest;

	UPROPERTY(EditAnywhere, Category = "Opções|Personagem")
	FName PlayerLegs;

	UPROPERTY(EditAnywhere, Category = "Opções|Personagem")
	bool bPlayerBoots = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Personagem")
	bool bPlayerGloves = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Personagem")
	bool bPlayerHolster = false;

	/** Placa em que a qualidade automática foi medida. */
	UPROPERTY(EditAnywhere, Category = "Opções|Vídeo")
	FString VideoAutoAdapter;

	/** -1: ainda não medida. */
	UPROPERTY(EditAnywhere, Category = "Opções|Vídeo")
	int32 VideoAutoLevel = 0;

	UPROPERTY(EditAnywhere, Category = "Opções|Vídeo", meta = (Adimensional))
	float VideoBrightness = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Opções|Vídeo")
	bool bVideoDynamicResolution = false;

	/** Campo de visão vertical, como na Godot. A câmera da Unreal usa o horizontal. */
	UPROPERTY(EditAnywhere, Category = "Opções|Vídeo", meta = (Units = "deg"))
	float VideoFov = 0.0f;

	/** 0: sem limite. */
	UPROPERTY(EditAnywhere, Category = "Opções|Vídeo")
	int32 VideoFpsLimit = 0;

	UPROPERTY(EditAnywhere, Category = "Opções|Vídeo")
	bool bVideoFullscreen = false;

	/** -1: automática. */
	UPROPERTY(EditAnywhere, Category = "Opções|Vídeo")
	int32 VideoQuality = 0;

	UPROPERTY(EditAnywhere, Category = "Opções|Vídeo", meta = (Adimensional))
	float VideoRenderScale = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Opções|Vídeo")
	bool bVideoShowFps = false;

	UPROPERTY(EditAnywhere, Category = "Opções|Vídeo")
	bool bVideoVsync = false;
};

/** scripts/core/settings.gd */
USTRUCT()
struct FMindSettingsRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Opções")
	FMindSettingsDefaults Defaults;

	/** Pixels renderizados por nível de qualidade. */
	UPROPERTY(EditAnywhere, Category = "Opções")
	TArray<int32> PixelBudget;

	UPROPERTY(EditAnywhere, Category = "Opções")
	TArray<FText> QualityNames;

	/** Ações que o jogador pode trocar de tecla. */
	UPROPERTY(EditAnywhere, Category = "Opções")
	TMap<FName, FText> Rebindable;
};

/** Uma linha dos créditos. Estilo "#" é título. */
USTRUCT()
struct FMindCreditLine
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Créditos")
	FString Style;

	UPROPERTY(EditAnywhere, Category = "Créditos")
	FText Text;
};

/** scripts/ui/credits_screen.gd */
USTRUCT()
struct FMindCreditsRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Créditos", meta = (TitleProperty = "Text"))
	TArray<FMindCreditLine> Text;
};

/** Uma barra de comparação entre dificuldades. */
USTRUCT()
struct FMindStatBar
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Interface")
	FText Label;

	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Adimensional))
	float Min = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Adimensional))
	float Max = 0.0f;
};

/** scripts/ui/gate_menu.gd */
USTRUCT()
struct FMindGateMenuRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Interface")
	TArray<FMindStatBar> Stats;
};

/** scripts/ui/hud.gd */
USTRUCT()
struct FMindHudRules
{
	GENERATED_BODY()

	/** Até onde o nome do inimigo mirado aparece. */
	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Units = "cm"))
	float NameAim = 0.0f;
};

/** scripts/ui/loading_screen.gd */
USTRUCT()
struct FMindLoadingRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Interface")
	TArray<FText> Tips;
};

/** scripts/ui/setting_row.gd */
USTRUCT()
struct FMindSettingRowRules
{
	GENERATED_BODY()

	/** Largura do controle deslizante, em pixels de uma tela de 1080 linhas. */
	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Adimensional))
	float Track = 0.0f;
};

/** Desenho do botão do mouse nas dicas de tecla: -1 esquerdo, 0 meio, 1 direito. */
USTRUCT()
struct FMindMouseGlyph
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Interface")
	int32 Side = 0;

	UPROPERTY(EditAnywhere, Category = "Interface")
	FText Label;
};

/** scripts/ui/ui_kit.gd: paleta e desenhos das teclas */
USTRUCT()
struct FMindUiKitRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Interface")
	FLinearColor Crimson = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Interface")
	FLinearColor CrimsonHot = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Interface")
	FLinearColor Gold = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Interface")
	FLinearColor Ivory = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Interface")
	FLinearColor Moon = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Interface")
	FLinearColor Moss = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Interface")
	FLinearColor Muted = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Interface")
	FLinearColor Panel = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Interface")
	FLinearColor Text = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Interface")
	TMap<FName, FMindMouseGlyph> Mouse;

	/** Seta do direcional do controle: direção na tela, com Y para baixo. */
	UPROPERTY(EditAnywhere, Category = "Interface")
	TMap<FString, FIntPoint> Pad;
};

USTRUCT()
struct FMindNumberStyle
{
	GENERATED_BODY()

	/** Corpo da letra, em pixels de uma tela de 1080 linhas. */
	UPROPERTY(EditAnywhere, Category = "Interface")
	int32 Size = 0;

	UPROPERTY(EditAnywhere, Category = "Interface")
	FLinearColor Color = FLinearColor::White;
};

/** scripts/ui/world_overlay.gd: números de dano e nomes */
USTRUCT()
struct FMindOverlayRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Interface")
	int32 MaxNumbers = 0;

	/** Até onde o nome aparece sobre a cabeça. */
	UPROPERTY(EditAnywhere, Category = "Interface", meta = (Units = "cm"))
	float NameRange = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Interface")
	TMap<EMindHitKind, FMindNumberStyle> Style;
};
