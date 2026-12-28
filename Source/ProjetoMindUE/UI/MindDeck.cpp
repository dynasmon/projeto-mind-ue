#include "UI/MindDeck.h"

#include "Audio/MindAudio.h"
#include "Combat/MindCombat.h"
#include "Combat/MindGuns.h"
#include "Combat/MindMage.h"
#include "Core/MindMatch.h"
#include "Core/MindMath.h"
#include "Core/MindScore.h"
#include "Core/MindStage.h"
#include "Data/MindCatalog.h"
#include "Data/MindEnemyData.h"
#include "Data/MindWeaponData.h"
#include "Enemies/MindEnemy.h"
#include "Fx/MindEffects.h"
#include "Horde/MindHorde.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"
#include "UI/MindInk.h"
#include "UI/MindKeys.h"
#include "UI/MindPainter.h"

using namespace MindInk;

namespace
{
	/** Janela ogival: meia largura do vidro, peitoril e onde o arco começa, em volta da origem do desenho. */
	constexpr double Half = 36.0;
	constexpr double Sill = 48.0;
	constexpr double Spring = -14.0;
	constexpr double Arc = 0.92 * Half * 2.0;
	/** Da origem ao alto da moldura. */
	constexpr double Above = 108.0;
	/** O especial é a janela maior. */
	constexpr double Large = 1.34;
	constexpr double LifeWide = 420.0;
	constexpr double BossWide = 760.0;
	constexpr double LowLife = 0.30;

	const TCHAR* const SlotActions[] = { TEXT("Skill1"), TEXT("Skill2"), TEXT("Skill3"), TEXT("SkillQ"), TEXT("Dash") };
	const TCHAR* const SwordSkills[] = { TEXT("Ascensão"), TEXT("Ciclone"), TEXT("Rajada"), TEXT("Onda Carmesim") };
	/** O som de cada classificação sobe sem sair do tom da música: acordes de sol, dó e fá menor. */
	constexpr double RankTones[] = { 1.0, 0.7492, 0.7492, 1.0, 1.0, 1.3348, 1.4983, 1.4983 };
	const TCHAR* const Roman[] = { TEXT(""), TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI"), TEXT("VII"), TEXT("VIII"), TEXT("IX"), TEXT("X") };

	/** Os vidros são do sangue do Guerreiro ou da cor do foco do Mago (scripts/ui/ui_kit.gd, glass_of). */
	FLinearColor GetGlass(const AMindHero& Hero)
	{
		const FName Focus = Hero.GetWeapon().Id;
		return !Hero.IsMage() ? Kit().Crimson : MindEffects::Hex(Focus == MindFocus::Staff ? TEXT("4a78d8") : Focus == MindFocus::Ring ? TEXT("b3122c") : TEXT("7434d6"));
	}

	const FMindSpecial& GetSpecial(const AMindHero& Hero)
	{
		return Hero.IsMage() ? MindData::Rules().Mage.Special : MindData::Rules().Warrior.Special;
	}

	FName GetIcon(const FString& Name) { return *(TEXT("icon_") + Name); }

	const TArray<FVector2D>& Lancet()
	{
		static const TArray<FVector2D> Points = []
		{
			constexpr double Center = Arc - Half;
			const double Whole = FMath::Acos(Center / Arc);
			TArray<FVector2D> Out = { { Half, Sill } };
			for (int32 I = 0; I <= 12; ++I)
			{
				Out.Add({ -Center + Arc * FMath::Cos(Whole * I / 12.0), Spring - Arc * FMath::Sin(Whole * I / 12.0) });
			}
			for (int32 I = 11; I >= 0; --I)
			{
				Out.Add({ Center - Arc * FMath::Cos(Whole * I / 12.0), Spring - Arc * FMath::Sin(Whole * I / 12.0) });
			}
			Out.Add({ -Half, Sill });
			return Out;
		}();
		return Points;
	}

	/** Parte da janela abaixo desta altura. */
	TArray<FVector2D> LancetBelow(double Y)
	{
		const TArray<FVector2D>& All = Lancet();
		TArray<FVector2D> Out;
		for (int32 I = 0; I < All.Num(); ++I)
		{
			const FVector2D& A = All[I];
			const FVector2D& B = All[(I + 1) % All.Num()];
			if (A.Y >= Y)
			{
				Out.Add(A);
			}
			if ((A.Y >= Y) != (B.Y >= Y))
			{
				Out.Add(FMath::Lerp(A, B, (Y - A.Y) / (B.Y - A.Y)));
			}
		}
		return Out;
	}

	void Glass(FMindPainter& Painter, const TArray<FVector2D>& Points, const FLinearColor& Up, const FLinearColor& Low)
	{
		Painter.Shape(Points, [&](const FVector2D& At) { return Mix(Up, Low, FMath::Clamp((At.Y + 82.0) / 130.0, 0.0, 1.0)); });
	}

	/** O vidro cheio até uma parte da altura, com a linha da superfície enquanto enche. */
	void Fluid(FMindPainter& Painter, double Y, const FLinearColor& Up, const FLinearColor& Low, const FLinearColor& Surface)
	{
		Glass(Painter, LancetBelow(Y), Up, Low);
		if (Surface.A > 0.0f && Y > -70.0)
		{
			const double Wide = Y > Spring ? Half : FMath::Sqrt(FMath::Max(0.0, FMath::Square(Arc) - FMath::Square(Spring - Y))) - (Arc - Half);
			Painter.Line({ -Wide, Y }, { Wide, Y }, Surface, 1.6);
		}
	}

	/** Lâmina fina: larga perto do meio, em ponta nas duas extremidades. */
	void Blade(FMindPainter& Painter, const FVector2D& Way, double From, double To, double Wide, const FLinearColor& Color)
	{
		const FVector2D Side = FVector2D(Way.Y, -Way.X) * Wide;
		const FVector2D Belly = Way * FMath::Lerp(From, To, 0.32);
		Painter.Shape({ Way * From, Belly + Side, Way * To, Belly - Side }, Color);
	}

	/** Duas linhas que somem para os lados a partir do meio. */
	void Wings(FMindPainter& Painter, const FVector2D& Middle, double From, double To, const FLinearColor& Color, double Width)
	{
		for (const double Side : { -1.0, 1.0 })
		{
			Painter.Fade(Middle + FVector2D(From * Side, 0.0), Middle + FVector2D(To * Side, 0.0), Color, Clear(Color, 0.0), Width);
		}
	}

	/** Barra de vida: fundo, o que acabou de sair, o que resta e a moldura de ferro. */
	void Rail(FMindPainter& Painter, const FVector2D& At, const FVector2D& Size, double Live, double Chip, const FLinearColor& Up, const FLinearColor& Low, double Iron, const FVector2D& Grow)
	{
		Painter.Fill(At - 2.0, Size + 4.0, MindEffects::Color(0.03, 0.012, 0.018, 0.88 * Up.A));
		Painter.Fill(At, { Size.X * Chip, Size.Y }, MindEffects::Color(1.0, 0.80, 0.55, 0.85 * Up.A));
		Painter.Fill(At, { Size.X * Live, Size.Y }, Up, Low);
		Painter.Fill(At + FVector2D(0.0, Size.Y * 0.15), { Size.X * Live, Size.Y * 0.125 }, White(0.22 * Up.A));
		Painter.Frame(TEXT("bar"), At - Grow, Size + Grow * 2.0, 34.0, Iron, White(Up.A));
	}

	FString GetStateName(const AMindHero& Hero)
	{
		const UMindHeroMovement& Movement = Hero.Movement();
		if (!Hero.IsAlive())
		{
			return TEXT("CAÍDO");
		}
		if (Hero.IsGhost())
		{
			return TEXT("ESPECIAL");
		}
		if (Hero.IsStunned())
		{
			return TEXT("DERRUBADO");
		}
		if (Hero.Combat().IsStarterReady() && !Movement.IsDashing())
		{
			return TEXT("INICIADOR");
		}
		switch (Movement.GetState())
		{
		case EMindPlayerState::Dash:
			return TEXT("ESQUIVA");
		case EMindPlayerState::Latch:
			return TEXT("PAREDE");
		case EMindPlayerState::Air:
			return TEXT("NO AR");
		default:
			break;
		}
		if (Hero.Combat().IsBusy())
		{
			return TEXT("COMBO");
		}
		if (Movement.GetState() == EMindPlayerState::Crouch)
		{
			return TEXT("AGACHADO");
		}
		return Movement.Velocity.Size() <= 30.0 ? TEXT("PARADO") : Movement.IsRunning() ? TEXT("CORRENDO") : TEXT("ANDANDO");
	}
}

FMindDeck::FMindDeck(AMindHero& InHero)
	: Hero(InHero)
	, Rosace(UMaterialInstanceDynamic::Create(MindData::Catalog(TEXT("Fx")).Find<UMaterialInterface>(TEXT("rosace")), nullptr))
{
}

void FMindDeck::Listen()
{
	UWorld& World = *Hero.GetWorld();
	UMindCombat& Combat = Hero.Combat();
	Combat.OnHit.AddSPLambda(this, [this](const FMindHit& Hit)
	{
		AimHit = 1.0;
		AimKill = Hit.bKilled ? 1.0 : AimKill;
	});
	Combat.OnSkillDenied.AddSPLambda(this, [this](EMindSkill Skill) { (Skill == EMindSkill::Special ? SpecialDenied : Slots[static_cast<int32>(Skill)].Denied) = 1.0; });
	Combat.OnSpecialReady.AddSPLambda(this, [this] { SpecialPop = 1.0; });
	Combat.OnComboChanged.AddSPLambda(this, [this](int32 Now)
	{
		if (Now > 0)
		{
			Hits = Now;
			HitPunch = 1.0;
		}
	});
	Hero.Guns().OnShot.AddSPLambda(this, [this](int32, const FVector&, const FMindAim&) { AimGap = 13.0; });
	Hero.OnEquipped.AddSPLambda(this, [this](const UMindWeaponData&) { WeaponPop = 1.0; });
	Hero.OnHurt.AddSPLambda(this, [this](const FMindHurt& Blow)
	{
		Hurt = 1.0;
		Veil = Blow.Kind == EMindHitKind::Heavy ? 1.0 : FMath::Max(Veil, 0.62);
	});
	Hero.OnHealed.AddSPLambda(this, [this](double) { Healed = 1.0; });
	UMindScore::Get(World).OnRankUp.AddSPLambda(this, [this](int32 Rank)
	{
		RankPunch = 1.0;
		Hero.GetWorld()->GetSubsystem<UMindAudio>()->Play(TEXT("rank"), 0.0, RankTones[Rank]);
	});

	UMindMatch::Get(World).OnScene.AddSPLambda(this, [this](EMindScene) { Reset(); });
	UMindHorde& Horde = UMindHorde::Get(World);
	Horde.OnWaveStarted.AddSPLambda(this, [this](int32 Wave, int32 Total)
	{
		const bool bLast = Wave == Total;
		Say(bLast ? FString(TEXT("Última horda")) : FString::Printf(TEXT("Horda %s"), Roman[Wave]), bLast ? TEXT("O senhor da guerra atravessa o portão") : TEXT("Os portões se abrem"));
	});
	Horde.OnWaveCleared.AddSPLambda(this, [this](int32 Wave, int32 Total)
	{
		if (Wave < Total)
		{
			Say(TEXT("Horda vencida"), TEXT("Respire: a próxima vem aí"));
		}
	});
	Horde.OnVictory.AddSPLambda(this, [this] { Say(TEXT("Portões selados"), TEXT("A praça é sua"), 4.0); });
	Horde.OnDefeat.AddSPLambda(this, [this] { Say(TEXT("Você caiu"), FString(), 4.0); });
	Horde.OnBossArrived.AddSPLambda(this, [this](AMindEnemy& Arrived)
	{
		Boss = &Arrived;
		BossChip = 1.0;
	});
}

void FMindDeck::Say(const FString& Title, const FString& Text, double Time)
{
	SpeechTitle = Title;
	SpeechText = Text;
	SpeechTime = Time;
	SpeechAge = 0.0;
}

void FMindDeck::Reset()
{
	SpeechTime = 0.0;
	Boss = nullptr;
	BossAlpha = StyleAlpha = HitPunch = RankPunch = Petals = 0.0;
	AimHit = AimKill = Hurt = Healed = Veil = 0.0;
	Chip = 1.0;
	Hits = LastLeft = Counted = 0;
	for (FSlot& Slot : Slots)
	{
		Slot = {};
	}
}

double FMindDeck::Beat(double Rate)
{
	return 0.5 + 0.5 * FMath::Sin(FApp::GetCurrentTime() * Rate);
}

bool FMindDeck::IsFight() const
{
	return UMindMatch::Get(*Hero.GetWorld()).GetScene() == EMindScene::Fight;
}

double FMindDeck::GetCooldown(int32 Slot) const
{
	return Slot == DashSlot ? Hero.Movement().GetDashCooldown() : Hero.Combat().GetCooldown(static_cast<EMindSkill>(Slot));
}

// --- a cada quadro ------------------------------------------------------------------------------

void FMindDeck::Advance(double Delta)
{
	const auto Fade = [Delta](double& Value, double Rate) { Value = FMath::Max(0.0, Value - Delta * Rate); };
	const UMindCombat& Combat = Hero.Combat();
	Fade(AimHit, 7.0);
	Fade(AimKill, 3.0);
	AimGap = MindMath::Approach(AimGap, Hero.Combat().IsAiming() ? 4.5 : 7.0, 14.0, Delta);

	for (int32 I = 0; I < SlotCount; ++I)
	{
		FSlot& Slot = Slots[I];
		const double Left = GetCooldown(I);
		if (Slot.Before > 0.0 && Left <= 0.0 && I != DashSlot)
		{
			Slot.Flash = 1.0;
			Hero.GetWorld()->GetSubsystem<UMindAudio>()->Play(TEXT("ready"));
		}
		Slot.Before = Left;
		Fade(Slot.Flash, 2.2);
		Fade(Slot.Denied, 4.0);
	}
	Filled = MindMath::Approach(Filled, Combat.GetPoints() / MindData::Rules().Combat.SpecialCost, 10.0, Delta);
	Full = MindMath::MoveToward(Full, Combat.IsSpecialFull() ? 1.0 : 0.0, Delta * 4.0);
	Fade(SpecialDenied, 4.0);
	Fade(SpecialPop, 1.6);
	Fade(WeaponPop, 2.5);
	Starter = MindMath::MoveToward(Starter, Combat.IsStarterReady() ? 1.0 : 0.0, Delta * 12.0);

	const double Life = Hero.GetHp() / Hero.GetMaxHp();
	Chip = FMath::Max(Life, Hurt < 0.7 ? MindMath::Approach(Chip, Life, 3.2, Delta) : Chip);
	Fade(Hurt, 2.4);
	Fade(Healed, 2.0);
	Fade(Veil, 1.9);
	AdvanceStyle(Delta);
	AdvanceHorde(Delta);
}

void FMindDeck::AdvanceStyle(double Delta)
{
	const UMindScore& Score = UMindScore::Get(*Hero.GetWorld());
	HitPunch = FMath::Max(0.0, HitPunch - Delta * 6.5);
	RankPunch = FMath::Max(0.0, RankPunch - Delta * 2.4);
	const bool bShow = Hero.Combat().GetCombo() > 0 || Score.Style > 0.05;
	StyleAlpha = MindMath::MoveToward(StyleAlpha, bShow ? 1.0 : 0.0, Delta * (bShow ? 9.0 : 2.2));
	// ao subir de classificação a rosácea recomeça do zero
	const double Progress = Score.GetProgress();
	Petals = MindMath::Approach(Progress < Petals - 0.5 ? 0.0 : Petals, Progress, 12.0, Delta);
	Rosace->SetVectorParameterValue(TEXT("Look"), FLinearColor(Petals, 1.0 + 1.6 * RankPunch * RankPunch, 0.0f, 0.72f));
	Rosace->SetVectorParameterValue(TEXT("Tint"), MindData::Rules().Style.RankColors[FMath::Min(Score.GetRank() + 1, UMindScore::Highest)]);
}

void FMindDeck::AdvanceHorde(double Delta)
{
	const UMindHorde& Horde = UMindHorde::Get(*Hero.GetWorld());
	SpeechAge += Delta;
	const int32 Left = Horde.GetLeft();
	LeftPop = Left != LastLeft ? 1.0 : FMath::Max(0.0, LeftPop - Delta * 5.0);
	LastLeft = Left;
	const int32 Seconds = FMath::CeilToInt32(Horde.GetWait());
	if (Seconds > 0 && Seconds <= 3 && Seconds != Counted)
	{
		Hero.GetWorld()->GetSubsystem<UMindAudio>()->Play(TEXT("count"));
	}
	Counted = Seconds;

	const bool bBoss = Boss.IsValid() && !Boss->IsHidden() && IsFight();
	BossAlpha = MindMath::MoveToward(BossAlpha, bBoss ? 1.0 : 0.0, Delta * 1.6);
	if (bBoss)
	{
		const double Life = static_cast<double>(Boss->GetTarget().Hp) / Boss->GetTarget().MaxHp;
		BossChip = FMath::Max(Life, MindMath::Approach(BossChip, Life, 2.6, Delta));
	}
}

// --- desenho ------------------------------------------------------------------------------------

void FMindDeck::Draw(FMindPainter& Painter) const
{
	const double Before = Painter.Alpha;
	const double Middle = Painter.GetWide() * 0.5;
	Painter.Alpha *= 1.0 - 0.92 * UMindStage::Get(*Hero.GetWorld()).Cine;
	DrawVeil(Painter);
	DrawAim(Painter);
	for (int32 I = 0; I < SlotCount; ++I)
	{
		DrawSlot(Painter, I, { Middle - 276.0 + 112.0 * I, Painter.GetTall() - 216.0 });
	}
	DrawSpecial(Painter, { Middle - 422.0, Painter.GetTall() - 286.0 });
	DrawStyle(Painter);
	DrawWeapon(Painter);
	DrawStarter(Painter);
	if (IsFight())
	{
		DrawLife(Painter);
		DrawHorde(Painter);
	}
	else if (bShowHelp)
	{
		DrawHelp(Painter);
	}
	DrawBoss(Painter);
	DrawSpeech(Painter);
	Painter.Alpha = Before;
}

/** Véu de sangue nas bordas: pisca ao apanhar e pulsa com pouca vida. */
void FMindDeck::DrawVeil(FMindPainter& Painter) const
{
	const double Life = Hero.GetHp() / Hero.GetMaxHp();
	const double Low = IsFight() ? (1.0 - MindMath::SmoothStep(0.10, 0.35, Life)) * (0.26 + 0.32 * Beat(7.5)) : 0.0;
	const double Alpha = Hero.IsAlive() ? FMath::Max(Veil * Veil * 0.85, Low) : 0.85;
	if (Alpha > 0.004)
	{
		const FVector2D Middle(Painter.GetWide() * 0.5, Painter.GetTall() * 0.5);
		Painter.Oval(Middle, Middle * 1.6404, { { 0.52, MindEffects::Color(0.5, 0.0, 0.02, 0.0) }, { 0.80, MindEffects::Color(0.45, 0.0, 0.02, 0.45 * Alpha) }, { 1.0, MindEffects::Color(0.22, 0.0, 0.01, 0.92 * Alpha) } }, 72);
	}
}

void FMindDeck::DrawAim(FMindPainter& Painter) const
{
	const FMindPainter::FAt Middle(Painter, { Painter.GetWide() * 0.5, Painter.GetTall() * 0.5 });
	const FLinearColor Color = Mix(Clear(Kit().Ivory, Hero.Combat().IsAiming() ? 0.96 : 0.70), Kit().CrimsonHot, AimHit);
	for (const double Edge : { 1.4, 0.0 })
	{
		const FLinearColor Ink = Edge > 0.0 ? Black(0.5) : Color;
		for (const FVector2D& Way : { FVector2D(0.0, -1.0), FVector2D(0.0, 1.0), FVector2D(-1.0, 0.0), FVector2D(1.0, 0.0) })
		{
			Blade(Painter, Way, AimGap - Edge, AimGap + (Way.Y > 0.0 ? 15.0 : 11.0) + Edge, 1.9 + Edge, Ink);
		}
		Painter.Lozenge(FVector2D::ZeroVector, 1.9 + Edge, 2.6 + Edge, Ink);
	}
	const double Mark = FMath::Max(AimHit, AimKill);
	if (Mark > 0.0)
	{
		const double Out = FMath::Lerp(21.0, 12.0, Mark) + 5.0 * AimKill;
		const FLinearColor Ink = Clear(AimKill > 0.0 ? Kit().CrimsonHot : MindEffects::Hex(TEXT("fff6e4")), Mark);
		for (const FVector2D& Way : { FVector2D(1.0, 1.0), FVector2D(-1.0, 1.0), FVector2D(1.0, -1.0), FVector2D(-1.0, -1.0) })
		{
			Blade(Painter, Way * UE_DOUBLE_INV_SQRT_2, Out * 0.8, Out * 1.55, 2.4, Ink);
		}
	}
}

/** Janela ogival: o vidro se enche de sangue enquanto a habilidade recarrega. */
void FMindDeck::DrawSlot(FMindPainter& Painter, int32 Index, const FVector2D& At) const
{
	const FSlot& Slot = Slots[Index];
	const bool bDash = Index == DashSlot;
	const double Left = GetCooldown(Index);
	const EMindSkill Skill = static_cast<EMindSkill>(Index);
	const double Whole = bDash ? static_cast<double>(Hero.Movement().DashCooldownTime) : Hero.Combat().GetCooldownTime(Skill);
	const FName Icon = GetIcon(bDash ? FString(TEXT("dash")) : Hero.IsMage() ? Hero.GetWeapon().Skills[Index].Icon.ToString() : UMindCombat::GetSkillId(Skill).ToString());
	const bool bMissing = Skill == EMindSkill::Barrage && !Hero.IsMage() && !Hero.HasPistols();
	const bool bStarter = bDash && Hero.Combat().IsStarterReady();
	const bool bReady = Left <= 0.0 && !bMissing;
	const FMindPainter::FAt Here(Painter, At + FVector2D(52.0 + FMath::Sin(Slot.Denied * 30.0) * 4.0 * Slot.Denied, Above));

	Glass(Painter, Lancet(), MindEffects::Color(0.030, 0.020, 0.026, 0.90), MindEffects::Color(0.060, 0.022, 0.032, 0.90));
	if (!bMissing)
	{
		const FLinearColor Blood = bStarter ? Darker(Kit().Moon, 0.35) : GetGlass(Hero);
		const double Share = 1.0 - FMath::Clamp(Left / Whole, 0.0, 1.0);
		Fluid(Painter, FMath::Lerp(Sill, -80.0, Share), Clear(Blood, bReady ? 0.16 : 0.42), Clear(Blood, bReady ? 0.78 : 0.62), Clear(Kit().CrimsonHot, bReady ? 0.0 : 0.9));
	}
	Painter.Picture(Icon, { -27.0, -39.0 }, { 54.0, 54.0 }, bStarter ? Mix(Kit().Moon, FLinearColor::White, 0.3) : bReady ? Kit().Ivory : Clear(Kit().Muted, bMissing ? 0.30 : 0.50));
	if (Slot.Flash > 0.0)
	{
		Glass(Painter, Lancet(), MindEffects::Color(1.0, 0.85, 0.75, 0.35 * Slot.Flash), MindEffects::Color(1.0, 0.45, 0.40, 0.60 * Slot.Flash));
	}
	if (Left > 0.0 && !bDash)
	{
		Painter.Write(Decimal(Left), { 0.0, 1.0 }, { .Font = EMindFont::Number, .Size = 36.0, .Color = Kit().Ivory, .Outline = 2.0, .OutlineColor = Black(0.6), .Anchor = 0.5 });
	}
	const FLinearColor Iron = bStarter ? MindEffects::Color(0.85, 0.95, 1.0) : bReady ? FLinearColor::White : MindEffects::Color(0.72, 0.70, 0.72, bMissing ? 0.62 : 1.0);
	Painter.Picture(TEXT("slot"), { -52.0, -Above }, { 104.0, 172.0 }, Mix(Iron, MindEffects::Color(1.0, 0.32, 0.32), Slot.Denied));
	const FString Key = MindKeys::GetLabel(SlotActions[Index], bPad);
	const double Wide = Painter.GetKeyWidth(Key, 19.0, 28.0);
	Painter.Key(Key, { -Wide * 0.5, Sill + 10.0 }, { Wide, 27.0 }, 19.0, bReady ? 1.0 : 0.75);
}

/** Especial: a janela maior, à esquerda das habilidades, enche com os pontos de combo. */
void FMindDeck::DrawSpecial(FMindPainter& Painter, const FVector2D& At) const
{
	const FMindPainter::FAt Here(Painter, At + FVector2D(75.0 + FMath::Sin(SpecialDenied * 30.0) * 5.0 * SpecialDenied, 150.0));
	const double Pulse = Beat(6.5);
	const FLinearColor Blood = Mix(GetGlass(Hero), FLinearColor::White, 0.12);
	if (Full > 0.0)
	{
		// clarão em volta quando está cheio
		const FVector2D Out((118.0 + 8.0 * Pulse) * (1.0 + 0.5 * SpecialPop));
		Painter.Oval({ 0.0, -12.0 }, Out, { { 0.0, Clear(Blood, 0.26 * Full) }, { 0.60, Clear(Blood, 0.22 * Full) }, { 0.80, Clear(Blood, 0.08 * Full) }, { 1.0, Clear(Blood, 0.0) } });
	}
	{
		const FMindPainter::FAt Window(Painter, FVector2D::ZeroVector, Large * (1.0 + 0.10 * SpecialPop + 0.02 * Pulse * Full));
		Glass(Painter, Lancet(), MindEffects::Color(0.030, 0.020, 0.026, 0.92), MindEffects::Color(0.060, 0.022, 0.032, 0.92));
		if (Filled > 0.005)
		{
			const double Ripple = (1.0 - Full) * FMath::Sin(FApp::GetCurrentTime() * 4.0) * 1.2;
			Fluid(Painter, FMath::Lerp(Sill, -80.0, Filled) + Ripple, Clear(Blood, FMath::Lerp(0.50, 0.75 + 0.25 * Pulse, Full)), Clear(Darker(Blood, 0.35), 0.90), Clear(Mix(Blood, FLinearColor::White, 0.4), Full < 1.0 ? 0.9 : 0.0));
		}
		Painter.Picture(GetIcon(GetSpecial(Hero).Icon.ToString()), { -28.0, -44.0 }, { 56.0, 56.0 }, Mix(Clear(Kit().Muted, 0.55), MindEffects::Hex(TEXT("fff4e2")), FMath::Max(Full, Filled * 0.45)));
		const FLinearColor Iron = Mix(MindEffects::Color(0.78, 0.76, 0.78), FLinearColor::White, Full * (0.6 + 0.4 * Pulse));
		Painter.Picture(TEXT("slot"), { -52.0, -Above }, { 104.0, 172.0 }, Mix(Iron, MindEffects::Color(1.0, 0.32, 0.32), SpecialDenied));
		if (Full < 0.5)
		{
			Painter.Write(FString::FromInt(Hero.Combat().GetPoints()), { 0.0, 38.0 }, { .Font = EMindFont::Number, .Size = 23.0, .Color = Kit().Ivory, .Outline = 2.0, .OutlineColor = Black(0.65), .Anchor = 0.5 });
		}
	}
	const FString Key = MindKeys::GetLabel(TEXT("Special"), bPad);
	const double Wide = Painter.GetKeyWidth(Key, 21.0, 32.0);
	Painter.Key(Key, { -Wide * 0.5, Sill * Large + 14.0 }, { Wide, 31.0 }, 21.0, 0.75 + 0.25 * Full);
}

/** Rosácea do estilo: cada pétala acesa é um doze avos da classificação. Embaixo, o contador de acertos. */
void FMindDeck::DrawStyle(FMindPainter& Painter) const
{
	if (StyleAlpha <= 0.0)
	{
		return;
	}
	const FMindStyleRules& Rules = MindData::Rules().Style;
	const UMindScore& Score = UMindScore::Get(*Hero.GetWorld());
	const double Before = Painter.Alpha;
	Painter.Alpha *= StyleAlpha;
	const FMindPainter::FAt Here(Painter, { Painter.GetWide() - 346.0, 10.0 });
	const FVector2D Center(160.0, 142.0);
	const double Pop = RankPunch * RankPunch;
	Painter.Shade({ -80.0, 212.0 }, { 480.0, 270.0 });
	{
		const FMindPainter::FAt Wheel(Painter, Center, 1.0 + 0.10 * Pop);
		constexpr double Glazed = 250.0 * 97.0 / 130.0;
		Painter.Pane(*Rosace, FVector2D(-Glazed * 0.5), FVector2D(Glazed));
		Painter.Picture(TEXT("medal"), FVector2D(-125.0), FVector2D(250.0));
	}
	const FLinearColor Ink = MindEffects::Color(0.02, 0.008, 0.012, 0.72);
	if (const int32 Rank = Score.GetRank(); Rank > 0)
	{
		const FLinearColor& Color = Rules.RankColors[Rank];
		const double Size = Rank >= 7 ? 64.0 : Rank == 6 ? 86.0 : 126.0;
		{
			const FMindPainter::FAt Letter(Painter, Center, 1.0 + 0.75 * Pop);
			Painter.Write(Rules.Ranks[Rank], { 0.0, Size * 0.325 }, { .Font = EMindFont::Black, .Size = Size, .Color = Mix(Color, FLinearColor::White, 0.15 + 0.85 * Pop), .Outline = 3.0, .OutlineColor = Ink, .Anchor = 0.5 });
		}
		Painter.Write(Rules.RankWords[Rank].ToString(), { Center.X, 300.0 }, { .Font = EMindFont::Strong, .Size = 33.0, .Color = Mix(Color, Kit().Ivory, 0.45), .Outline = 2.0, .OutlineColor = Ink, .Anchor = 0.5 });
	}
	if (const double Share = Hero.Combat().GetComboShare(); Share > 0.0)
	{
		const FString Count = FString::FromInt(Hits);
		const double CountWide = Painter.Measure(Count, EMindFont::Number, 98.0);
		const double Left = Center.X - (CountWide + 12.0 + Painter.Measure(TEXT("HITS"), EMindFont::Number, 40.0)) * 0.5;
		{
			const FMindPainter::FAt Number(Painter, { Left + CountWide * 0.5, 358.0 }, 1.0 + 0.30 * HitPunch * HitPunch, -1.7);
			Painter.Write(Count, { 0.0, 34.0 }, { .Font = EMindFont::Number, .Size = 98.0, .Color = Mix(Kit().Ivory, FLinearColor::White, HitPunch), .Outline = 3.0, .OutlineColor = Ink, .Anchor = 0.5 });
		}
		Painter.Write(TEXT("HITS"), { Left + CountWide + 12.0, 390.0 }, { .Font = EMindFont::Number, .Size = 40.0, .Color = Kit().CrimsonHot, .Outline = 2.0, .OutlineColor = Ink });
		const FVector2D Middle(Center.X, 420.0);
		Wings(Painter, Middle, 14.0, 140.0, Clear(Kit().Gold, 0.45), 1.4);
		for (const double Side : { -1.0, 1.0 })
		{
			Painter.Shape({ Middle + FVector2D(12.0 * Side, -3.2), Middle + FVector2D((12.0 + 118.0 * Share) * Side, 0.0), Middle + FVector2D(12.0 * Side, 3.2) }, Kit().CrimsonHot);
		}
		Painter.Picture(TEXT("gem_on"), Middle - 20.0, FVector2D(40.0));
	}
	Painter.Alpha = Before;
}

void FMindDeck::DrawWeapon(FMindPainter& Painter) const
{
	const FMindPainter::FAt Here(Painter, { 30.0, Painter.GetTall() - 178.0 });
	const UMindWeaponData& Weapon = Hero.GetWeapon();
	Painter.Picture(TEXT("plaque"), FVector2D::ZeroVector, { 110.0, 150.0 });
	const FVector2D Size = Painter.GetSize(Weapon.Id);
	Painter.Picture(Weapon.Id, { 86.0 - 24.0 * WeaponPop, 8.0 }, { 60.0 * Size.X / Size.Y, 60.0 }, White(0.94));
	Painter.Write(Weapon.DisplayName.ToString(), { 90.0, 104.0 }, { .Font = EMindFont::Strong, .Size = 31.0, .Color = Kit().Ivory, .Outline = 2.0 });
	Painter.Write(MindData::Rules().Player.Classes[Hero.GetHeroClass()].Name.ToString().ToUpper() + TEXT("  ·  ") + GetStateName(Hero), { 90.0, 130.0 }, { .Font = EMindFont::Caps, .Size = 19.0, .Color = Kit().Gold, .Outline = 2.0 });
}

/** Janela do golpe iniciador, depois da esquiva. */
void FMindDeck::DrawStarter(FMindPainter& Painter) const
{
	if (Starter <= 0.0)
	{
		return;
	}
	const FMindPainter::FAt Here(Painter, { Painter.GetWide() * 0.5, Painter.GetTall() * 0.5 + 96.0 });
	const FString From = MindKeys::GetLabel(TEXT("Dash"), bPad);
	const FString To = MindKeys::GetLabel(TEXT("Attack"), bPad);
	const double FromWide = Painter.GetKeyWidth(From, 23.0, 32.0);
	Painter.Key(From, { -20.0 - FromWide, -26.0 }, { FromWide, 32.0 }, 23.0, Starter);
	Painter.Key(To, { 20.0, -26.0 }, { Painter.GetKeyWidth(To, 23.0, 32.0), 32.0 }, 23.0, Starter);
	const FLinearColor Moon = Clear(Kit().Moon, Starter);
	Painter.Line({ { 2.0, -16.0 }, { 9.0, -10.0 }, { 2.0, -4.0 } }, [&](double) { return Moon; }, 2.2);
	Painter.Line({ -9.0, -10.0 }, { 8.0, -10.0 }, Moon, 2.2);
	Wings(Painter, { 0.0, 14.0 }, 0.0, 74.0, Clear(Kit().Gold, 0.5 * Starter), 1.3);
	const double Share = Hero.Combat().GetStarterShare();
	Painter.Lozenge({ 0.0, 14.0 }, 66.0 * Share + 0.1, 2.5, Moon);
}

/** Vida: brasão e barra de ferro no alto, à esquerda. O rastro claro mostra o que acabou de ser perdido. */
void FMindDeck::DrawLife(FMindPainter& Painter) const
{
	const FMindPainter::FAt Corner(Painter, { 48.0, 40.0 });
	Painter.Shade({ -170.0, -120.0 }, { 760.0, 300.0 });
	const FMindPainter::FAt Here(Painter, { FMath::Sin(Hurt * 40.0) * 5.0 * Hurt, 0.0 });
	const double Life = FMath::Clamp(Hero.GetHp() / Hero.GetMaxHp(), 0.0, 1.0);
	const bool bLow = Life < LowLife && Hero.IsAlive();
	Painter.Picture(TEXT("medal"), { -22.0, -30.0 }, { 116.0, 116.0 });
	const FLinearColor Dark = MindEffects::Color(0.05, 0.018, 0.026, 0.95);
	Painter.Oval({ 36.0, 28.0 }, FVector2D(34.5), { { 0.0, Dark }, { 0.97, Dark }, { 1.0, Clear(Dark, 0.0) } });
	Painter.Picture(Hero.IsMage() ? TEXT("icon_classe_mago") : TEXT("icon_classe_guerreiro"), { 9.0, 1.0 }, { 54.0, 54.0 }, Mix(Kit().Ivory, Kit().CrimsonHot, Hurt));
	Painter.Write(MindData::Rules().Player.Classes[Hero.GetHeroClass()].Name.ToString(), { 106.0, 22.0 }, { .Font = EMindFont::Strong, .Size = 31.0, .Color = Kit().Ivory, .Outline = 2.0 });
	FLinearColor Up = Mix(Kit().CrimsonHot, FLinearColor::White, FMath::Max(Hurt * 0.7, Healed * 0.35));
	Up = Mix(Up, MindEffects::Hex(TEXT("ff6a5a")), bLow ? Beat(9.0) * 0.5 : 0.0);
	Rail(Painter, { 104.0, 32.0 }, { LifeWide, 20.0 }, Life, Chip, Up, Mix(Darker(Kit().Crimson, 0.30), FLinearColor::White, Hurt * 0.5), 1.45, { 35.0, 11.5 });
	Painter.Write(FString::Printf(TEXT("%d / %d"), FMath::CeilToInt32(Hero.GetHp()), FMath::RoundToInt32(Hero.GetMaxHp())), { 104.0 + LifeWide + 44.0, 50.0 },
		{ .Font = EMindFont::Number, .Size = 24.0, .Color = bLow ? Kit().CrimsonHot : Kit().Ivory, .Outline = 2.0, .OutlineColor = Black(0.6) });
}

TArray<FMindControl> FMindDeck::GetControls(const AMindHero& Hero, bool bPad)
{
	const bool bMage = Hero.IsMage();
	const auto Skill = [&](int32 Index) { return bMage ? Hero.GetWeapon().Skills[Index].DisplayName.ToString() : FString(SwordSkills[Index]); };
	const auto Of = [bPad](std::initializer_list<const TCHAR*> Actions)
	{
		TArray<FString> Keys;
		for (const TCHAR* Action : Actions)
		{
			Keys.Add(MindKeys::GetLabel(Action, bPad));
		}
		return Keys;
	};
	const auto Either = [bPad](TArray<FString> Keyboard, TArray<FString> Pad) { return bPad ? Pad : Keyboard; };
	return {
		{ TEXT("Mover"), Either({ TEXT("W"), TEXT("A"), TEXT("S"), TEXT("D") }, { TEXT("L") }) }, { TEXT("Correr"), Of({ TEXT("Run") }) }, { TEXT("Pular / pulo duplo / parede"), Of({ TEXT("Jump") }) },
		{ TEXT("Agachar"), Either(Of({ TEXT("Crouch") }), Of({ TEXT("CrouchToggle") })) }, { TEXT("Esquiva"), Of({ TEXT("Dash") }) }, { bMage ? TEXT("Combo de magias") : TEXT("Combo de espada"), Of({ TEXT("Attack") }) },
		{ TEXT("Iniciador"), Of({ TEXT("Dash"), TEXT("Attack") }) }, { (bMage ? Hero.GetWeapon().Channel->DisplayName.ToString() : FString(TEXT("Pistolas"))) + TEXT(" (segurar)"), Of({ TEXT("Shoot") }) },
		{ Skill(0), Of({ TEXT("Skill1") }) }, { Skill(1), Of({ TEXT("Skill2") }) }, { Skill(2), Of({ TEXT("Skill3") }) }, { Skill(3), Of({ TEXT("SkillQ") }) },
		{ TEXT("Especial: ") + GetSpecial(Hero).Name.ToString(), Of({ TEXT("Special") }) }, { bMage ? TEXT("Trocar de foco") : TEXT("Trocar de espada"), Either({ TEXT("RODA") }, { TEXT("← →") }) } };
}

/** No treino, o lugar da vida fica com os controles e o convite para a luta. */
void FMindDeck::DrawHelp(FMindPainter& Painter) const
{
	const TArray<FMindControl> Controls = GetControls(Hero, bPad);
	const FMindPainter::FAt Here(Painter, { 48.0, 40.0 });
	constexpr double Step = 33.0;
	Painter.Shade({ -230.0, -160.0 }, { 860.0, 330.0 + Step * Controls.Num() });
	Painter.Write(TEXT("Treino"), { 0.0, 26.0 }, { .Font = EMindFont::Strong, .Size = 36.0, .Color = Kit().Ivory, .Outline = 2.0 });
	Painter.Fade({ 0.0, 42.0 }, { 400.0, 42.0 }, Clear(Kit().Gold, 0.55), Clear(Kit().Gold, 0.0), 1.4);
	const auto Row = [&](double Y, const FString& Text, const TArray<FString>& Keys, const FLinearColor& Color)
	{
		Painter.Write(Text, { 0.0, Y }, { .Font = EMindFont::Body, .Size = 25.0, .Color = Color, .Outline = 1.0 });
		double X = Painter.Measure(Text, EMindFont::Body, 25.0) + 14.0;
		for (const FString& Key : Keys)
		{
			const double Wide = Painter.GetKeyWidth(Key, 18.0);
			Painter.Key(Key, { X, Y - 20.0 }, { Wide, 26.0 }, 18.0);
			X += Wide + 5.0;
		}
	};
	Row(74.0, TEXT("Escolher o portão e lutar"), { bPad ? TEXT("START") : TEXT("G") }, Kit().Gold);
	double Y = 74.0 + Step + 6.0;
	for (const FMindControl& Control : Controls)
	{
		Row(Y, Control.Text, Control.Keys, Kit().Text);
		Y += Step;
	}
}

/** Sob a vida, a onda e quantos faltam. Nos últimos segundos da pausa, a contagem no meio da tela. */
void FMindDeck::DrawHorde(FMindPainter& Painter) const
{
	const UMindHorde& Horde = UMindHorde::Get(*Hero.GetWorld());
	const FString Title = FString::Printf(TEXT("Horda %d de %d"), FMath::Max(Horde.GetWave(), 1), Horde.GetRank().Waves);
	constexpr double Y = 150.0;
	Painter.Write(Title, { 152.0, Y }, { .Font = EMindFont::Strong, .Size = 28.0, .Color = Kit().Ivory, .Outline = 2.0 });
	const double X = 152.0 + Painter.Measure(Title, EMindFont::Strong, 28.0) + 18.0;
	const FMindText Gold = { .Font = EMindFont::Bold, .Size = 25.0, .Color = Kit().Gold, .Outline = 2.0 };
	const double Wait = Horde.GetWait();
	if (Horde.GetPhase() == EMindPhase::Fight)
	{
		const int32 Left = Horde.GetLeft();
		Painter.Lozenge({ X, Y - 9.0 }, 5.0 + 2.0 * LeftPop, 8.0 + 3.0 * LeftPop, Kit().CrimsonHot);
		Painter.Write(FString::Printf(TEXT("%d %s"), Left, Left == 1 ? TEXT("inimigo") : TEXT("inimigos")), { X + 16.0, Y }, Gold);
	}
	else if (Horde.GetPhase() == EMindPhase::Breath)
	{
		Painter.Write(FString::Printf(TEXT("próxima em %d"), FMath::CeilToInt32(Wait)), { X, Y }, Gold);
	}
	if (Wait > 0.0 && Wait <= 3.0)
	{
		const double Share = 1.0 - FMath::Frac(Wait);
		const double Alpha = 1.0 - MindMath::SmoothStep(0.7, 1.0, Share);
		const FMindPainter::FAt Number(Painter, { Painter.GetWide() * 0.5, Painter.GetTall() * 0.36 }, 1.0 + 0.6 * FMath::Square(1.0 - FMath::Min(Share * 3.0, 1.0)));
		Painter.Write(FString::FromInt(FMath::CeilToInt32(Wait)), { 0.0, 50.0 }, { .Font = EMindFont::Number, .Size = 150.0, .Color = Clear(Kit().Ivory, Alpha), .Outline = 4.0, .OutlineColor = MindEffects::Color(0.03, 0.01, 0.02, 0.7), .Anchor = 0.5 });
	}
}

/** Anúncio no alto da tela, em letra de lápide. */
void FMindDeck::DrawSpeech(FMindPainter& Painter) const
{
	if (SpeechAge >= SpeechTime)
	{
		return;
	}
	const double Alpha = FMath::Min(SpeechAge / 0.25, 1.0) * (1.0 - MindMath::SmoothStep(SpeechTime - 0.6, SpeechTime, SpeechAge));
	const FMindPainter::FAt Here(Painter, { Painter.GetWide() * 0.5, 232.0 });
	Painter.Shade({ -620.0, -190.0 }, { 1240.0, 340.0 }, Alpha);
	{
		const FMindPainter::FAt Title(Painter, FVector2D::ZeroVector, 1.0 + 0.18 * FMath::Cube(1.0 - FMath::Min(SpeechAge / 0.35, 1.0)));
		const FLinearColor Halo = Clear(UMindHorde::Get(*Hero.GetWorld()).GetRank().Color, 0.16 * Alpha);
		Painter.Write(SpeechTitle, FVector2D::ZeroVector, { .Font = EMindFont::Logo, .Size = 112.0, .Color = Halo, .Outline = 6.0, .OutlineColor = Clear(Halo, 1.0), .Anchor = 0.5 });
		Painter.Write(SpeechTitle, FVector2D::ZeroVector, { .Font = EMindFont::Logo, .Size = 112.0, .Color = Clear(Kit().Ivory, Alpha), .Outline = 3.0, .OutlineColor = MindEffects::Color(0.02, 0.008, 0.012, 0.85), .Anchor = 0.5 });
	}
	Wings(Painter, { 0.0, 34.0 }, 26.0, 380.0 * FMath::Min(SpeechAge / 0.5, 1.0), Clear(Kit().Gold, 0.8 * Alpha), 1.8);
	Painter.Picture(TEXT("gem_on"), { -20.0, 14.0 }, FVector2D(40.0), White(Alpha));
	Painter.Write(SpeechText, { 0.0, 84.0 }, { .Font = EMindFont::Title, .Size = 32.0, .Color = Clear(Kit().Gold, Alpha), .Outline = 2.0, .OutlineColor = Black(0.6), .Anchor = 0.5 });
}

void FMindDeck::DrawBoss(FMindPainter& Painter) const
{
	if (BossAlpha <= 0.0 || !Boss.IsValid())
	{
		return;
	}
	const UMindEnemyData& Data = Boss->GetData();
	const FMindPainter::FAt Here(Painter, { Painter.GetWide() * 0.5, 28.0 });
	const FString Name = Data.GetTitle();
	const double Wide = Painter.Measure(Name, EMindFont::Black, 38.0);
	// em tela estreita, foge dos números da vida
	const double Left = FMath::Max(-Wide * 0.5, 740.0 - Painter.GetWide() * 0.5);
	Painter.Shade({ Left - Wide * 0.45, 0.0 }, { Wide * 1.9, 104.0 }, BossAlpha);
	Painter.Write(Name, { Left, 63.0 }, { .Font = EMindFont::Black, .Size = 38.0, .Color = Clear(MindData::Rules().Enemy.Threat.Last(), BossAlpha), .Outline = 2.0, .OutlineColor = MindEffects::Color(0.02, 0.0, 0.01, 0.75) });
	const UMindTarget& Target = Boss->GetTarget();
	const FVector2D At(-BossWide * 0.5, 6.0);
	const FVector2D Size(BossWide, 17.0);
	const FLinearColor Up = Boss->IsAngry() ? MindEffects::Hex(TEXT("ff4a3a")) : Kit().CrimsonHot;
	Rail(Painter, At, Size, FMath::Clamp(static_cast<double>(Target.Hp) / Target.MaxHp, 0.0, 1.0), BossChip, Clear(Up, BossAlpha), Clear(Darker(Kit().Crimson, 0.4), BossAlpha), 1.35, { 32.0, 10.5 });
	// onde ele entra em fúria
	const double Rage = At.X + BossWide * Data.EnrageAt;
	Painter.Line({ Rage, At.Y }, { Rage, At.Y + Size.Y }, Clear(Kit().Gold, 0.8 * BossAlpha), 2.0);
}
