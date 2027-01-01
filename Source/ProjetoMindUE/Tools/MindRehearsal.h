#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "Tools/MindBot.h"
#include "MindRehearsal.generated.h"

class AMindHero;
class FJsonObject;
struct FMindFakePadWire;
class FJsonValue;

/**
 * Joga sozinho um roteiro em JSON, fotografa nos instantes pedidos e grava o tempo de cada quadro. É como se conferem o visual
 * e o desempenho sem ninguém no teclado. Só existe com `-MindEnsaio=<arquivo>` na linha de comando.
 *
 * `cena` é uma lista em ordem de tempo; `t` em segundos do jogo, ou `depois` em segundos contados do passo anterior; lugares em cm:
 *   {"t": 0, "lugar": [x, y, z], "guinada": -90}   põe o herói num ponto
 *   {"t": 0, "boneco": 2, "lado": 90}              o mesmo, a 1,7 m deste boneco do treino e virado para ele
 *   {"t": 0, "olhar": [guinada, altura]}           vira a câmera; com "em": segundos, vira aos poucos
 *   {"t": 0, "vista": [x, y, z, guinada, altura, campo]}   câmera livre; [] volta para a do herói
 *   {"t": 1, "andar": [frente, direita], "correr": true}
 *   {"t": 2, "faz": "pular"}                       pular, esquivar, atacar, lancar, girar, rajada, onda, requiem (já com os pontos), atirar e parar
 *                                                  (o gatilho fica preso), trocar (de espada), agachar, curar, imortal, cair (morto), matar (todos os inimigos), treino, relampago,
 *                                                  menu (a primeira tela), arsenal (ou fechá-lo), pausar (ou voltar), limpar (some com a interface)
 *   {"t": 2, "goblins": [[x, y], ...], "calmos": true}   com "classe": "ork_bruto", outro inimigo; "calmos" não atacam; [x, y, z] fora do chão da praça
 *   {"t": 2, "ataca": "esmagar"}                   todos os que têm esse ataque o começam agora
 *   {"t": 2, "abate": [x, y, lançamento], "forte": true}   mata todos com um golpe nesta direção, que ainda os lança a tantos cm/s para cima
 *   {"t": 0, "luta": 2, "sorteio": 7}              começa as hordas na dificuldade pedida, de 0 a 3
 *   {"t": 0, "robo": 0.6}                          daqui em diante joga o robô, com este reflexo, e a entrada não manda no herói; menor que zero, ele para
 *   {"t": 2, "aperta": "W"}  {"t": 3, "solta": "W"}  {"t": 3, "mouse": [x, y]}   entrada de verdade; o mouse anda isto a cada quadro
 *   {"t": 2, "toca": "W"}                          aperta e solta
 *   {"t": 2, "ponteiro": [0.5, 0.5]}               põe o ponteiro neste ponto da tela, de 0 a 1, para os menus
 *   {"t": 2, "aponta": "Opções", "parte": 0.5}     põe o ponteiro nesta opção ou aba do menu aberto, a esta parte da largura; num controle deslizante, do trilho
 *   {"t": 2, "eixos": {"Gamepad_LeftY": 1}}        direcionais e gatilhos do controle; ficam assim até mudar
 *   {"t": 2, "foco": false}                        outra janela passa para a frente; true, o jogo volta
 *   {"t": 2, "controle": "DualSense"}              liga um controle de PlayStation de mentira, por cabo; "DualShock 4" é o outro, e "" o tira da tomada
 *   {"t": 2, "mensagem": "01 80 80 80 80 00 00 00 28"}   o que este controle manda, byte a byte, como chegaria do Windows (ver MindPads); o resto é zero
 *   {"t": 2, "confere": {"tela": "pausa", "passo": [530, 550]}}   cobra o que deve valer agora, com um valor ou [mínimo, máximo]; os nomes estão em `Read`.
 *                                                  O que não bater vai para o registro como erro, e no fim ele diz quantas foram e quantas erradas.
 *                                                  Também é erro o motor apagar e refazer as letras da interface, que é um engasgo
 *   {"t": 2, "estilo": 4.5}                        segura a classificação neste valor, de 0 a 7, com a música e a rosácea; menor que zero, solta
 *   {"t": 0, "gravar": true}                       grava em som.wav o que sai nas caixas, até o fim
 *   {"t": 3, "foto": "nome"}   {"t": 3, "comando": "stat gpu"}   {"t": 4, "medir": "trecho"}   {"t": 9, "fim": true}
 *
 * Ao lado de `cena`:
 *   "teclado": true                                quem manda no herói é a entrada (`aperta`, `solta`, `mouse` e `eixos`), como numa partida
 *   "abertura": [0.5, 3]                           fotografa a tela de carregamento nestes segundos: abertura_0.png, abertura_1.png
 *   "menu": true                                   abre na primeira tela, como para uma pessoa; sem isto, direto no treino
 *   "opcoes": {"bGameBlood": "False"}              opções do jogo, pelo nome do campo de FMindSettingsDefaults. Nenhuma fica guardada
 */
UCLASS()
class UMindRehearsal : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Tick(float DeltaTime) override;
	/** O roteiro também aperta a pausa, e precisa sair dela. */
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override;

private:
	void SetOptions() const;
	void Play(const FJsonObject& Step);
	void Do(const FString& What);
	/** Um valor do jogo neste instante: `tela`, `marcado`, `parado`, `passo`, `tecla.dash`, `opcao.AudioMusic`... Nada se o nome não existir. */
	TSharedPtr<FJsonValue> Read(const FString& What) const;
	void Check(const FJsonObject& Wanted);
	void PointAt(const FString& Label, double Share);
	void Record();
	void Finish();
	/** A tela de carregamento ainda cobre tudo: o tempo do roteiro não começou. */
	void WatchOpening();
	AMindHero* GetHero() const;

	struct FFrame
	{
		double Time = 0.0;
		FString Part;
		double Frame = 0.0;
		double Game = 0.0;
		double Render = 0.0;
		double Gpu = 0.0;
		FVector Hero = FVector::ZeroVector;
		/** Do inimigo mais próximo, ou -1, e quantos estão vivos. */
		double Nearest = -1.0;
		int32 Living = 0;
		/** O arranjo que se ouve e o tempo da música da luta. */
		int32 Level = 0;
		double Music = 0.0;
	};

	TArray<TSharedPtr<FJsonObject>> Steps;
	TMap<FName, FString> Options;
	TArray<FFrame> Frames;
	/** Segundos em que a tela de carregamento é fotografada, e quantas fotos já saíram. */
	TArray<double> Openings;
	int32 Opened = 0;
	double OpeningTime = 0.0;
	FString Folder;
	FString Part;
	int32 Next = 0;
	int32 Checked = 0;
	int32 Wrong = 0;
	bool bKeyboard = false;
	/** O roteiro mandou o herói cair, e ele ainda está de pé. */
	bool bFalling = false;
	bool bRecording = false;
	/** O mouse, os direcionais e os gatilhos: quanto cada um manda por quadro. */
	TMap<FKey, double> Axes;
	/** O controle de mentira que está ligado. */
	TSharedPtr<FMindFakePadWire> Wire;
	double Clock = 0.0;
	/** Quadros até a cena estar pronta: materiais compilados e luz assentada. */
	int32 Wait = 0;
	/** A classificação presa pelo roteiro. */
	TOptional<double> Style;
	/** Quem joga, se não for o roteiro. */
	TOptional<FMindBot> Bot;
	/** A câmera virando aos poucos. */
	FRotator LookFrom = FRotator::ZeroRotator;
	FRotator LookTo = FRotator::ZeroRotator;
	double LookStart = 0.0;
	double LookTime = 0.0;
	FVector2D Walk = FVector2D::ZeroVector;
	bool bRun = false;
};
