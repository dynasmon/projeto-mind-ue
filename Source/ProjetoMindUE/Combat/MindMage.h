#pragma once

#include "Components/ActorComponent.h"
#include "MindMage.generated.h"

class AMindHero;
class UMindMage;
class UMindTarget;
struct FMindAttack;

/** Os três focos do Mago, pelo nome que têm nos dados. */
namespace MindFocus
{
	inline const FName Staff = TEXT("staff");
	inline const FName Ring = TEXT("ring");
	inline const FName Glove = TEXT("glove");
}

/** Os instantes de uma magia, para som, luz e desenho. */
enum class EMindSpellBeat : uint8
{
	/** Saiu do foco (`From`) para o chão escolhido (`To`). */
	Cast,
	/** Caiu em `To` mais um da série: coluna, caco, descarga do passo (`From` é o meio do caminho), pulso da gaiola (`From` é o alto dela). */
	Fall,
	/** O mago vai atravessar a praça num instante, de `From` a `To`. */
	Step,
	/** O sol negro parou em `From` e começa a puxar para `To`. */
	Hold,
	/** O fim: o sol desaba, a lança estoura, a mão se fecha. `From` é o centro e `To`, o chão. */
	Burst,
	/** A descarga vai de `From` a alguém em `To`. */
	Leap,
	/** Um pulso da magia canalizada, do foco (`From`) até onde ela chega (`To`). */
	Pulse
};

/** Um caco de vitral caindo. */
struct FMindShard
{
	int32 Id = 0;
	/** Onde ele vai bater, e quanto falta. */
	FVector At = FVector::ZeroVector;
	double Left = 0.0;

	static constexpr double FallTime = 0.26;
};

/** Uma magia em curso. Mira e dano são os do lançamento: a magia seguinte não muda os desta. */
struct FMindSpell
{
	/** Não se repete: quem desenha sabe qual é qual. */
	int32 Id = 0;
	const FMindAttack* Attack = nullptr;
	int32 Damage = 0;
	double Age = 0.0;

	// --- no lançamento ---
	/** O foco de onde saiu, e os pés do mago. */
	FVector From = FVector::ZeroVector;
	FVector Feet = FVector::ZeroVector;
	/** O chão escolhido pela mira, e quem estava nela. */
	FVector Goal = FVector::ZeroVector;
	TWeakObjectPtr<UMindTarget> Prey;

	// --- agora ---
	FVector At = FVector::ZeroVector;
	/** Onde estava no quadro anterior: o caminho inteiro acerta. */
	FVector Before = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	/** Centímetros já voados, ou a abertura da roda no quadro anterior. */
	double Gone = 0.0;
	/** Quantos da série já caíram, e quanto falta para o próximo. */
	int32 Done = 0;
	double Wait = 0.0;
	/** Segunda metade: o sol parou, a roda volta, a mão se fechou. */
	bool bTurned = false;
	/** Quem ela já acertou, ou quem as correntes prendem. */
	TArray<TWeakObjectPtr<UMindTarget>> Struck;
	/** As luas dão um descanso a cada um depois de ferir. */
	TMap<TWeakObjectPtr<UMindTarget>, double> Rest;
	TArray<FMindShard> Shards;

	/** O que ela faz a cada quadro; verdadeiro quando acabou. */
	bool (UMindMage::*Advance)(FMindSpell&, double) = nullptr;
};

/**
 * Mago: três focos, cada um com combo, iniciador, magia de canalizar no botão secundário e quatro magias (scripts/combat/mage.gd).
 * Aqui ficam alvos, tempo e dano; a fila, as recargas e os pontos são de UMindCombat, e o desenho, de Fx/MindMageView.
 */
UCLASS()
class PROJETOMINDUE_API UMindMage : public UActorComponent
{
	GENERATED_BODY()

public:
	// --- chamados pelo combate ---
	/** Escolhe onde a próxima magia vai cair: quem estiver sob a mira ou, sem ninguém, o chão para onde a câmera aponta. */
	void Aim(const FMindAttack& Attack);
	/** O gesto terminou: a magia sai. */
	void Release(const FMindAttack& Attack);
	/** Magias em curso, vida roubada e braços. Vale também durante o especial. */
	void Advance(double Delta);
	/** Depois dos golpes: a magia do botão secundário. */
	void AdvanceChannel(double Delta);
	void StopChannel();
	/** Desfaz tudo na hora: recomeço de partida ou troca de classe. */
	void Halt();
	/** O anel devolve parte do dano como vida. */
	void HandleHit(int32 Damage);

	// --- consultas ---
	/** Onde vai cair a magia que está no gesto. */
	const FVector& GetGoal() const { return Goal; }
	bool IsChanneling() const { return bChanneling; }
	/** Há quanto tempo o botão está preso. */
	double GetHoldTime() const { return HoldTime; }
	const FVector& GetAimPoint() const { return AimPoint; }
	/** Quem a magia canalizada alcança. */
	UMindTarget* GetPrey() const { return Prey.Get(); }
	/** Parte de cada golpe que as luas em órbita seguram. */
	double GetAbsorb() const;
	/** De 0 a 1, por braço (esquerdo e direito): quanto está erguido, e o coice. */
	double GetWeight(int32 Side) const;
	double GetRecoil(int32 Side) const;
	const TArray<TSharedRef<FMindSpell>>& GetLive() const { return Live; }
	/** Lugar de uma das luas em órbita. */
	FVector GetMoon(const FMindSpell& Spell, int32 Index) const;
	/** Abertura da roda de lâminas. */
	static double GetWaltzRadius(const FMindSpell& Spell);

	DECLARE_MULTICAST_DELEGATE_FourParams(FOnBeat, EMindSpellBeat, const FMindAttack&, const FVector& /*de*/, const FVector& /*até*/);
	FOnBeat OnBeat;

private:
	AMindHero& Hero() const;
	FVector FindGround(const FVector& At) const;
	/** Para onde vai uma magia que voa: o corpo de quem estava na mira, ou o peito de alguém no ponto escolhido. */
	FVector GetFlight(const FMindSpell& Spell, const FVector& From) const;

	TSharedRef<FMindSpell> Make(const FMindAttack& Attack);
	void Strike(const FMindSpell& Spell, UMindTarget& Target, const FVector& From, const FVector& Direction);
	/** Dano em volta de um ponto do chão, menos em quem ela já acertou. Devolve quem foi atingido. */
	TArray<UMindTarget*> Burst(const FMindSpell& Spell, const FVector& At, double Radius, bool bOutward = true);
	/** Voa o que cabe no quadro. Verdadeiro se chegou ao fim do alcance ou bateu no cenário. */
	bool Fly(FMindSpell& Spell, double Speed, double Reach, double Delta);
	void AddNeedle(const FMindAttack& Attack, const FVector& From, const FVector& Direction);
	/** A descarga salta do último atingido para o mais próximo dele, e assim por diante. */
	void Leap(const FMindAttack& Attack, TArray<UMindTarget*> Struck, int32 Count, int32 Damage);

	// --- no lançamento ---
	void StrikeGoal(FMindSpell& Spell);
	void StrikeAround(FMindSpell& Spell);
	void StrikeAhead(FMindSpell& Spell);
	void CastMoonBlade(FMindSpell& Spell);
	void CastNeedles(FMindSpell& Spell);
	void CastChains(FMindSpell& Spell);
	void CastLance(FMindSpell& Spell);
	void CastClaw(FMindSpell& Spell);
	void CastThunderStep(FMindSpell& Spell);
	void CastCage(FMindSpell& Spell);

	// --- a cada quadro ---
	bool FlyMoonBlade(FMindSpell& Spell, double Delta);
	bool RaiseColumns(FMindSpell& Spell, double Delta);
	bool TurnMoons(FMindSpell& Spell, double Delta);
	bool RainGlass(FMindSpell& Spell, double Delta);
	bool PullToSun(FMindSpell& Spell, double Delta);
	bool FlyNeedle(FMindSpell& Spell, double Delta);
	bool GrowThorns(FMindSpell& Spell, double Delta);
	bool Impale(FMindSpell& Spell, double Delta);
	bool TurnWaltz(FMindSpell& Spell, double Delta);
	bool DrainChained(FMindSpell& Spell, double Delta);
	bool FlyLance(FMindSpell& Spell, double Delta);
	bool BurstTrail(FMindSpell& Spell, double Delta);
	bool ShockCaged(FMindSpell& Spell, double Delta);
	bool CloseHand(FMindSpell& Spell, double Delta);

	// --- canalizar ---
	void Pulse(const FMindAttack& Attack);
	void PulseMoonRay(const FMindAttack& Attack);
	void PulseArc(const FMindAttack& Attack);
	/** Sem ninguém na mira, o arco procura o mais alinhado e próximo à frente. */
	UMindTarget* FindArcPrey(const FMindAttack& Attack, UMindTarget* Aimed) const;

	/** Escolhidos por `Aim` para a próxima magia, e a cada quadro para a canalizada. */
	FVector Goal = FVector::ZeroVector;
	TWeakObjectPtr<UMindTarget> Prey;

	TArray<TSharedRef<FMindSpell>> Live;
	int32 SpellCount = 0;
	/** Vida que o anel ainda pode devolver. */
	double Steal = 0.0;

	bool bChanneling = false;
	double HoldTime = 0.0;
	double PulseWait = 0.0;
	FVector AimPoint = FVector::ZeroVector;
	double ArmWeight = 0.0;
};
