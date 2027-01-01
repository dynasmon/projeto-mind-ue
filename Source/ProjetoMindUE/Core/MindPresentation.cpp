#include "Core/MindPresentation.h"

#include "Audio/MindAudio.h"
#include "Combat/MindCombat.h"
#include "Combat/MindDummy.h"
#include "Combat/MindGuns.h"
#include "Combat/MindMage.h"
#include "Combat/MindEclipse.h"
#include "Combat/MindRequiem.h"
#include "Combat/MindTarget.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/MindHitStop.h"
#include "Core/MindMatch.h"
#include "Core/MindMath.h"
#include "Core/MindStage.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Enemies/MindEnemy.h"
#include "Enemies/MindHexes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fx/MindCasings.h"
#include "Fx/MindEffects.h"
#include "Fx/MindFx.h"
#include "Horde/MindHorde.h"
#include "Horde/MindPortal.h"
#include "Player/MindCameraManager.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"
#include "Player/MindPlayerController.h"
#include "TimerManager.h"
#include "World/MindProps.h"
#include "World/MindWeather.h"

namespace
{
	/** Correndo a esta velocidade, em cm/s, o passo soa cheio. */
	constexpr double FullStep = 980.0;
	/** Abaixo desta altura o chão da praça está molhado. */
	constexpr double WetHeight = 12.0;
	/** Altura do golpe, a partir dos pés. */
	constexpr double SwingHeight = 112.0;
	constexpr double HardLanding = 1300.0;

	FName Voice(const AMindEnemy& Enemy, const TCHAR* What) { return *FString::Printf(TEXT("%s_%s"), *Enemy.GetData().Voice.ToString(), What); }
	bool IsBig(const AMindEnemy& Enemy) { return Enemy.GetData().IsBig(); }
	bool IsBoss(const AMindEnemy& Enemy) { return Enemy.GetData().Threat >= 3; }

	/** O rugido do senhor da guerra é o dos orks, mais grave e mais alto. */
	constexpr double BossRoar = 4.0;
	constexpr double BossPitch = 0.72;
	/** Até onde o passo de um ork treme a câmera, em cm. */
	constexpr double TremorReach = 900.0;
	/** Volume do zumbido dos portões e segundos até ele sumir. */
	constexpr float HumFade = 1.6f;
	const FVector HumPlace(0.0, 0.0, 200.0);
}

UMindFx& UMindPresentation::Fx() const
{
	return *GetWorld()->GetSubsystem<UMindFx>();
}

UMindAudio& UMindPresentation::Audio() const
{
	return *GetWorld()->GetSubsystem<UMindAudio>();
}

AMindCameraManager* UMindPresentation::Camera() const
{
	const APlayerController* Player = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	return Player ? Cast<AMindCameraManager>(Player->PlayerCameraManager) : nullptr;
}

void UMindPresentation::Shake(double Trauma, double FovKick) const
{
	if (AMindCameraManager* View = Camera())
	{
		View->AddTrauma(Trauma);
		View->KickFov(FovKick);
	}
}

void UMindPresentation::Rumble(double Weak, double Strong, double Seconds) const
{
	if (AMindPlayerController* Player = Cast<AMindPlayerController>(Hero->GetController()))
	{
		Player->Rumble(Weak, Strong, Seconds);
	}
}

void UMindPresentation::Later(double Seconds, TFunction<void()> Do)
{
	FTimerHandle Unused;
	GetWorld()->GetTimerManager().SetTimer(Unused, FTimerDelegate::CreateWeakLambda(this, MoveTemp(Do)), Seconds, false);
}

void UMindPresentation::Wet(const FVector& At, double Strength)
{
	MindEffects::Splash(Fx(), At, Strength);
	GetWorld()->GetSubsystem<UMindWeather>()->Ripple(At, Strength);
}

// --- herói --------------------------------------------------------------------------------------

void UMindPresentation::Follow(AMindHero& InHero)
{
	Hero = &InHero;
	FollowMovement();
	FollowCombat();
	FollowSpecial();
	FollowLife();
}

void UMindPresentation::FollowMovement()
{
	Hero->OnFootstep.AddWeakLambda(this, [this](int32, const FVector& At) { HandleStep(At); });
	Hero->OnLanded.AddUObject(this, &UMindPresentation::HandleLanding);
	Hero->OnJumped.AddWeakLambda(this, [this](EMindJump Kind)
	{
		const FVector Feet = Hero->GetFeet();
		if (Kind == EMindJump::Ground)
		{
			Audio().PlayAt(TEXT("jump"), Feet);
			Wet(Feet, 0.45);
			return;
		}
		Audio().PlayAt(TEXT("double_jump"), Feet, Kind == EMindJump::Wall ? -2.0 : 0.0);
		MindEffects::AirRing(Fx(), Feet + FVector(0.0, 0.0, Kind == EMindJump::Wall ? 60.0 : 10.0));
	});
	Hero->OnDashed.AddWeakLambda(this, [this]
	{
		Audio().PlayAt(TEXT("dash"), Hero->GetChest());
		Wet(Hero->GetFeet(), 0.8);
		UMindStage::Get(*GetWorld()).Rush();
		Shake(0.0, 5.0);
		Rumble(0.25, 0.0, 0.10);
	});
	Hero->OnAfterimage.AddWeakLambda(this, [this] { Fx().Ghost(Hero->Parts, Hero->IsMage() ? Hero->GetWeapon().Color : MindEffects::Hex(TEXT("6ea8ff")), 0.26); });
	Hero->OnLatched.AddWeakLambda(this, [this](const FVector&)
	{
		Audio().PlayAt(TEXT("latch"), Hero->GetChest());
		if (AMindCameraManager* View = Camera())
		{
			View->Dip(80.0);
		}
	});
}

void UMindPresentation::HandleStep(const FVector& At)
{
	const EMindPlayerState State = Hero->Movement().GetState();
	const double Speed = Hero->GetVelocity().Size2D();
	if (!Hero->Movement().IsMovingOnGround() || State == EMindPlayerState::Dash || Speed < 60.0)
	{
		return;
	}
	const double K = FMath::Min(Speed / FullStep, 1.0);
	const double Quiet = State == EMindPlayerState::Crouch ? -9.0 : 0.0;
	Audio().PlayAt(TEXT("step"), At, FMath::Lerp(-7.0, 0.0, K) + Quiet);
	if (Hero->GetFeet().Z < WetHeight)
	{
		Audio().PlayAt(TEXT("step_wet"), At, FMath::Lerp(-8.0, 0.0, K) + Quiet);
		if (Speed > 400.0)
		{
			Wet(FVector(At.X, At.Y, Hero->GetFeet().Z), 0.10 + 0.28 * K);
		}
	}
	if (Speed > 700.0)
	{
		Audio().PlayAt(TEXT("cloth"), At);
		if (AMindCameraManager* View = Camera())
		{
			View->Dip(10.0);
		}
	}
}

void UMindPresentation::HandleLanding(double Impact)
{
	if (Impact < 200.0)
	{
		return;
	}
	const double K = FMath::Min(Impact / 1800.0, 1.0);
	const bool bHard = Impact > HardLanding;
	const FVector Feet = Hero->GetFeet();
	Audio().PlayAt(bHard ? TEXT("land_heavy") : TEXT("land"), Feet, FMath::Lerp(-8.0, 0.0, K));
	Wet(Feet, 0.25 + 0.75 * K);
	if (bHard)
	{
		MindEffects::DummyLanded(Fx(), Feet, 0.6);
	}
	if (AMindCameraManager* View = Camera())
	{
		View->Dip(80.0 + 260.0 * K);
		View->AddTrauma(bHard ? 0.22 : 0.0);
	}
}

void UMindPresentation::FollowCombat()
{
	UMindCombat& Combat = Hero->Combat();
	Combat.OnHit.AddUObject(this, &UMindPresentation::HandleHit);
	Combat.OnAttackStarted.AddUObject(this, &UMindPresentation::HandleSwing);
	Combat.OnAttackImpact.AddUObject(this, &UMindPresentation::HandleSwingImpact);
	Combat.OnSkillDenied.AddWeakLambda(this, [this](EMindSkill) { Audio().Play(TEXT("denied")); });
	Combat.OnSkillUsed.AddWeakLambda(this, [this](EMindSkill Skill) { Shake(0.0, Skill == EMindSkill::Barrage ? -3.0 : 0.0); });
	Combat.OnWeaponDrawn.AddWeakLambda(this, [this](bool bOut)
	{
		Audio().PlayAt(Hero->IsMage() ? (bOut ? TEXT("focus_draw") : TEXT("focus_rest")) : (bOut ? TEXT("draw") : TEXT("sheathe")), Hero->GetChest());
	});
	Hero->Mage().OnBeat.AddUObject(this, &UMindPresentation::HandleSpell);
	Hero->OnEquipped.AddWeakLambda(this, [this](const UMindWeaponData&) { Audio().Play(TEXT("ui_equip")); });
	Hero->Guns().OnShot.AddUObject(this, &UMindPresentation::HandleShot);
	GetWorld()->GetSubsystem<UMindCasings>()->OnLanded.AddWeakLambda(this, [this](const FVector& At) { Audio().PlayAt(TEXT("casing"), At); });
}

void UMindPresentation::HandleSwing(const FMindAttack& Attack)
{
	const FVector Chest = Hero->GetChest();
	if (Hero->IsMage())
	{
		Audio().PlayAt(TEXT("cast"), Chest, Attack.Cooldown > 0.0f ? 0.0 : -4.0);
		Magic.WindUp(Fx(), *Hero, Attack);
	}
	else
	{
		Audio().PlayAt(Hero->GetWeapon().SwingSfx, Chest, 0.0, Attack.Kind == EMindHitKind::Heavy ? 0.92 : 1.0);
		if (Attack.Id == TEXT("starter") || Attack.Id == TEXT("spin") || Attack.Id == TEXT("launcher"))
		{
			Audio().PlayAt(Attack.Id, Chest);
		}
	}
	if (Hero->GetWeapon().IsStarter(Attack))
	{
		Shake(0.0, 3.0);
	}
}

void UMindPresentation::HandleSwingImpact(const FMindAttack& Attack)
{
	if (Hero->IsMage())
	{
		// a magia conta o que faz por HandleSpell
		return;
	}
	const FVector Feet = Hero->GetFeet();
	const FVector Forward = Hero->GetActorForwardVector();
	const FVector At = Feet + FVector(0.0, 0.0, SwingHeight);
	const double Yaw = Hero->GetActorRotation().Yaw;
	const double Radius = Hero->GetWeapon().ArcRadius * Attack.CrescentScale;
	const double Range = Hero->GetWeapon().AttackRange;
	UMindProps::Get(*GetWorld()).Strike(Feet + Forward * Range * 0.55 + FVector(0.0, 0.0, 40.0), Range * 0.6, Forward * (Attack.Kind == EMindHitKind::Heavy || Attack.Kind == EMindHitKind::Starter ? 430.0 : 270.0));
	if (Attack.Id == TEXT("wave"))
	{
		Audio().PlayAt(TEXT("wave"), At);
		Shake(0.14);
	}
	else if (Attack.Id == TEXT("spin"))
	{
		// meia volta na inclinação: os arcos correm no sentido da lâmina
		Fx().Crescent(At, Yaw, 174.3, Radius, MindEffects::Hex(TEXT("9ec5ff")), 0.30);
		Fx().Crescent(At, Yaw + 180.0, 185.7, Radius * 1.08, MindEffects::Hex(TEXT("ff5a6f")), 0.34);
		MindEffects::GroundSlam(Fx(), Feet, MindEffects::Hex(TEXT("7aa6ff")), 0.8);
		Shake(0.16);
	}
	else if (Attack.Id == TEXT("launcher"))
	{
		Fx().Crescent(At + Forward * 30.0, Yaw, Attack.CrescentTilt, Radius, Attack.Color, 0.28);
		Wet(Feet + Forward * 120.0, 1.0);
	}
	else if (Attack.bCrescent)
	{
		Fx().Crescent(At + Forward * 25.0, Yaw, Attack.CrescentTilt, Radius, Attack.Color, 0.26);
	}
	if (Attack.Id == TEXT("slash3") && Hero->Movement().IsMovingOnGround())
	{
		MindEffects::GroundSlam(Fx(), Feet + Forward * FMath::Min(Hero->GetWeapon().AttackRange * 0.62, 220.0), MindEffects::Color(0.75, 0.80, 1.0, 0.5), 0.45);
	}
}

void UMindPresentation::HandleSpell(EMindSpellBeat Beat, const FMindAttack& Attack, const FVector& From, const FVector& To)
{
	Magic.Handle(Fx(), *Hero, Beat, Attack, From, To);
	const FName Spell = Attack.Spell;
	if (Beat == EMindSpellBeat::Cast)
	{
		// as que caem longe soam onde caem
		static const TSet<FName> Distant = { TEXT("plenilunio"), TEXT("colunas"), TEXT("vitrais"), TEXT("empalar"), TEXT("correntes"), TEXT("raio"), TEXT("abismo") };
		const FMindPresentationRules& Rules = MindData::Rules().Presentation;
		if (const FName* Sound = Rules.SpellSfx.Find(Spell))
		{
			Audio().PlayAt(*Sound, Distant.Contains(Spell) ? To : Hero->GetChest());
		}
		if (const float* Force = Rules.SpellShake.Find(Spell))
		{
			Shake(*Force);
		}
	}
	else if (Beat == EMindSpellBeat::Pulse)
	{
		Audio().PlayAt(Spell == TEXT("luar") ? TEXT("moon_ray") : Spell == TEXT("arco") ? TEXT("arc") : TEXT("needle"), Hero->GetChest());
	}
	else if (Beat == EMindSpellBeat::Hold)
	{
		Audio().PlayAt(TEXT("eclipse_pull"), To);
	}
	else if (Beat == EMindSpellBeat::Burst)
	{
		Audio().PlayAt(Spell == TEXT("eclipse") ? TEXT("eclipse_burst") : Spell == TEXT("lanca") ? TEXT("blood_burst") : TEXT("abyss_crush"), To);
	}
	else if (Beat == EMindSpellBeat::Fall)
	{
		if (Spell == TEXT("vitrais"))
		{
			Audio().PlayAt(TEXT("glass_hit"), To);
		}
		else if (Spell == TEXT("gaiola"))
		{
			Audio().PlayAt(TEXT("arc"), To + FVector(0.0, 0.0, 100.0));
		}
		else if (Spell == TEXT("passo") && To.Equals(From, 1.0))
		{
			// as três descargas são um trovão só
			Audio().PlayAt(TEXT("thunder_near"), To, -3.0);
		}
	}
}

void UMindPresentation::HandleShot(int32 Side, const FVector& Muzzle, const FMindAim& Aim)
{
	MindEffects::Shot(Fx(), Muzzle, Aim.Point, Aim.bScenery ? &Aim.Normal : nullptr);
	Audio().PlayAt(TEXT("shot"), Muzzle, 0.0, Side == 0 ? 1.0 : 1.06);
	if (Aim.bScenery)
	{
		Audio().PlayAt(TEXT("ricochet"), Aim.Point);
	}
	UMindProps::Get(*GetWorld()).Strike(Aim.Point, 40.0, (Aim.Point - Muzzle).GetSafeNormal() * 190.0);
	const FVector Outward = Hero->GetActorRightVector() * (Side == 0 ? -1.0 : 1.0);
	GetWorld()->GetSubsystem<UMindCasings>()->Drop(Muzzle - Hero->GetActorForwardVector() * 18.0,
		Outward * FMath::FRandRange(120.0, 220.0) + FVector(0.0, 0.0, FMath::FRandRange(180.0, 280.0)) + Hero->GetVelocity() * 0.5);
	Shake(0.055);
	Rumble(0.0, 0.22, 0.05);
}

void UMindPresentation::HandleHit(const FMindHit& Hit)
{
	const AMindEnemy* Enemy = Cast<AMindEnemy>(Hit.Target->GetOwner());
	const bool bStrong = Hit.Kind == EMindHitKind::Heavy || Hit.Kind == EMindHitKind::Starter;
	const bool bTick = Hit.Kind == EMindHitKind::Tick;
	const bool bGun = Hit.Kind == EMindHitKind::Gun;
	// tudo o que o Mago acerta brilha na cor do foco dele
	const FLinearColor* Focus = Hero->IsMage() ? &Hero->GetWeapon().Color : nullptr;
	if (!bTick)
	{
		MindEffects::Impact(Fx(), Hit.Point, Hit.Direction, Hit.Kind, !Enemy, Focus);
	}
	else if (FMath::RandBool())
	{
		Fx().Sprite({ TEXT("flare"), Hit.Point, Focus ? *Focus : MindEffects::Hex(TEXT("ff5a6f")), 30.0, 90.0, 0.09 });
	}
	if (bStrong)
	{
		UMindStage::Get(*GetWorld()).Punch(1.0, Focus ? *Focus : MindEffects::Hex(Hit.Kind == EMindHitKind::Starter ? TEXT("7aa2ff") : TEXT("ff2f42")));
	}
	if (Enemy)
	{
		MindEffects::Wound(Fx(), Hit.Point, Hit.Direction, Enemy->GetFeet(), bStrong, bTick || bGun ? 0.35 : 1.0);
		Audio().PlayAt(bGun ? TEXT("flesh_gun") : bTick ? TEXT("flesh_light") : Focus ? TEXT("flesh_magic") : bStrong || Hero->GetWeapon().bHeavy ? TEXT("flesh_heavy") : TEXT("flesh_blade"), Hit.Point, bTick ? -5.0 : 0.0);
		if (!Hit.bKilled && !bTick && FMath::FRand() < 0.55)
		{
			Audio().PlayAt(Voice(*Enemy, TEXT("hurt")), Hit.Target->GetTop());
		}
	}
	else if (!bTick)
	{
		Audio().PlayAt(bGun ? FName(TEXT("hit_gun")) : bStrong ? FName(TEXT("hit_heavy")) : Hero->GetWeapon().HitSfx, Hit.Point);
		if (!bGun)
		{
			Audio().PlayAt(TEXT("straw"), Hit.Point, bStrong ? 0.0 : -3.0);
		}
	}
	// a queda de um chefe para o tempo por mais que um golpe
	GetWorld()->GetSubsystem<UMindHitStop>()->Stop(Hit.bKilled && Enemy && IsBoss(*Enemy) ? 0.15 : Hit.Hitstop);
	Shake(FMath::Clamp(Hit.Shake * 2.1, 0.04, 0.5), Hit.bKilled ? -3.0 : 0.0);
	if (bStrong)
	{
		Rumble(0.4, 0.8, 0.16);
	}
	else if (!bTick && !bGun)
	{
		Rumble(0.3, 0.35, 0.09);
	}
}

void UMindPresentation::FollowSpecial()
{
	Hero->Combat().OnSpecialReady.AddWeakLambda(this, [this]
	{
		Audio().Play(TEXT("special_ready"));
		Fx().Burst(TEXT("mote"), Hero->GetChest(), FVector::UpVector, Hero->IsMage() ? Hero->GetWeapon().Color : MindEffects::Hex(TEXT("ff2a40")), 1.0, 60.0);
	});
	Hero->Requiem().OnBeat.AddWeakLambda(this, [this](EMindRequiemBeat Beat, const FVector& From, const FVector& To)
	{
		Requiem.Handle(Fx(), *Hero, Beat, From, To);
		switch (Beat)
		{
		case EMindRequiemBeat::Started:
			Audio().Play(TEXT("requiem_start"));
			Shake(0.0, 8.0);
			Rumble(0.6, 0.6, 0.4);
			break;
		case EMindRequiemBeat::Vanished:
			Audio().PlayAt(TEXT("requiem_vanish"), From);
			break;
		case EMindRequiemBeat::Cut:
			Audio().PlayAt(TEXT("requiem_cut"), (From + To) / 2.0, 0.0, FMath::FRandRange(0.9, 1.15));
			Shake(0.10);
			break;
		case EMindRequiemBeat::Sheathing:
			Audio().Play(TEXT("requiem_end"));
			break;
		case EMindRequiemBeat::Click:
			UMindStage::Get(*GetWorld()).Break();
			Shake(0.8);
			Rumble(0.9, 1.0, 0.5);
			break;
		default:
			break;
		}
	});
	Hero->Eclipse().OnBeat.AddWeakLambda(this, [this](EMindEclipseBeat Beat, int32 Which)
	{
		Eclipse.Handle(Fx(), *Hero, Beat, Which);
		const FVector& Home = Hero->Eclipse().GetHome();
		switch (Beat)
		{
		case EMindEclipseBeat::Started:
			Audio().Play(TEXT("eclipse_start"));
			Shake(0.0, 8.0);
			Rumble(0.6, 0.6, 0.4);
			break;
		case EMindEclipseBeat::Bell:
			Audio().Play(TEXT("bell"));
			break;
		case EMindEclipseBeat::Ring:
			// cada anel ronca mais grave que o anterior
			Audio().PlayAt(TEXT("spires"), Home, 0.0, 1.08 - 0.08 * Which);
			Shake(0.32);
			break;
		case EMindEclipseBeat::Drag:
			Audio().PlayAt(TEXT("eclipse_pull"), Home + FVector(0.0, 0.0, 400.0), 3.0);
			break;
		case EMindEclipseBeat::Fall:
			Audio().Play(TEXT("eclipse_final"));
			UMindStage::Get(*GetWorld()).Break(0.8);
			Shake(1.0);
			Rumble(1.0, 1.0, 0.6);
			break;
		default:
			break;
		}
	});
}

void UMindPresentation::FollowLife()
{
	Hero->OnHurt.AddUObject(this, &UMindPresentation::HandleHurt);
	Hero->OnEvaded.AddWeakLambda(this, [this](const FVector&)
	{
		Audio().Play(TEXT("evade"));
		Fx().Shock({ Hero->GetChest(), 160.0, Hero->GetWeapon().Color, 1.6, 0.3 });
		Shake(0.0, 4.0);
	});
	Hero->OnHealed.AddWeakLambda(this, [this](double Amount)
	{
		if (Amount >= 8.0)
		{
			Fx().Burst(TEXT("mote"), Hero->GetChest(), FVector::UpVector, MindEffects::Color(1.0, 0.25, 0.3), 0.7, 40.0);
		}
	});
	Hero->OnDied.AddWeakLambda(this, [this]
	{
		Audio().PlayAt(TEXT("hero_death"), Hero->GetChest());
		Audio().PlayAt(TEXT("player_hit_heavy"), Hero->GetChest());
		Fx().Mark(EMindMark::Blood, Hero->GetFeet(), 160.0, MindEffects::Color(0.30, 0.01, 0.02), 14.0, 1.6);
		Shake(0.8);
	});
}

void UMindPresentation::HandleHurt(const FMindHurt& Hurt)
{
	const bool bStrong = Hurt.Kind == EMindHitKind::Heavy;
	const FVector Chest = Hero->GetChest();
	Audio().PlayAt(bStrong ? TEXT("player_hit_heavy") : TEXT("player_hit"), Chest);
	Audio().PlayAt(TEXT("hero_pain"), Chest);
	MindEffects::Wound(Fx(), Chest, Hurt.Away, Hero->GetFeet(), false, 0.7);
	MindEffects::Flare(Fx(), Chest, MindEffects::Color(1.0, 0.25, 0.2), bStrong ? 160.0 : 100.0, 0.12);
	if (Hurt.Absorbed > 0.0)
	{
		// a manopla ou as luas seguraram parte
		Fx().Shock({ Chest, 130.0, Hero->GetWeapon().Color, 1.3, 0.24 });
	}
	if (bStrong)
	{
		GetWorld()->GetSubsystem<UMindHitStop>()->Stop(0.07);
	}
	Shake(bStrong ? 0.62 : 0.30);
	Rumble(bStrong ? 0.8 : 0.4, bStrong ? 1.0 : 0.3, bStrong ? 0.28 : 0.14);
}

// --- alvos --------------------------------------------------------------------------------------

void UMindPresentation::Follow(AMindDummy& Dummy)
{
	Dummy.OnLanded.AddWeakLambda(this, [this](const FVector& At, double Force)
	{
		MindEffects::DummyLanded(Fx(), At, Force);
		Audio().PlayAt(TEXT("dummy_land"), At, FMath::Lerp(-8.0, 0.0, Force));
	});
	Dummy.GetTarget().OnDied.AddWeakLambda(this, [this](UMindTarget& Target)
	{
		MindEffects::DummyDied(Fx(), Target.GetCenter());
		Audio().PlayAt(TEXT("dummy_die"), Target.GetCenter());
	});
	Dummy.GetTarget().OnRestored.AddWeakLambda(this, [this](UMindTarget& Target)
	{
		MindEffects::DummyBack(Fx(), Target.GetFeet());
		Audio().PlayAt(TEXT("dummy_back"), Target.GetCenter());
	});
}

void UMindPresentation::Follow(UMindHorde& Horde)
{
	Horde.OnJoined.AddWeakLambda(this, [this](AMindEnemy& Enemy) { Follow(Enemy); });
	Horde.OnRaised.AddWeakLambda(this, [this](AMindPortal& Portal) { Follow(Portal); });
	Horde.OnWaveStarted.AddWeakLambda(this, [this](int32, int32) { Audio().Play(TEXT("wave_start")); });
	Horde.OnWaveCleared.AddWeakLambda(this, [this](int32 Wave, int32 Total)
	{
		if (Wave < Total)
		{
			Audio().Play(TEXT("wave_clear"));
		}
	});
	Horde.OnBossArrived.AddWeakLambda(this, [this](AMindEnemy& Boss)
	{
		Audio().PlayAt(TEXT("ork_roar"), Boss.GetTarget().GetCenter(), BossRoar, BossPitch);
		Shake(0.5);
	});
	Horde.OnEssence.AddWeakLambda(this, [this](double)
	{
		MindEffects::Flare(Fx(), Hero->GetChest(), MindEffects::Color(1.0, 0.2, 0.25), 70.0, 0.14);
		Audio().PlayAt(TEXT("essence"), Hero->GetChest());
	});
	UMindMatch::Get(*GetWorld()).OnScene.AddWeakLambda(this, [this](EMindScene Scene)
	{
		if (Scene == EMindScene::Result)
		{
			Audio().Play(UMindMatch::Get(*GetWorld()).HasWon() ? TEXT("victory") : TEXT("defeat"));
		}
		else
		{
			UMindProps::Get(*GetWorld()).Restore();
		}
	});
	FollowHexes();
}

void UMindPresentation::Follow(AMindPortal& Portal)
{
	Portal.OnOpened.AddWeakLambda(this, [this](AMindPortal& From)
	{
		const FVector At = From.GetActorLocation();
		Fx().Sigil({ FMindSigil::EStyle::Cathedral, At, 340.0, From.GetColor(), 4.0, 0.9, 0.5 });
		Fx().Mark(EMindMark::Cracks, At, 300.0, From.GetColor(), 5.0, 0.12);
		Fx().Burst(TEXT("debris"), At, FVector::UpVector, MindEffects::Color(0.12, 0.11, 0.13), 1.0, 160.0);
		Fx().Burst(TEXT("shade"), At + FVector(0.0, 0.0, 60.0), FVector::UpVector, From.GetColor(), 1.0, 130.0);
		Audio().PlayAt(TEXT("portal_open"), At + HumPlace);
	});
	Portal.OnClosed.AddWeakLambda(this, [this](AMindPortal& From) { Audio().PlayAt(TEXT("portal_close"), From.GetActorLocation() + HumPlace); });
	Portal.OnCrossed.AddWeakLambda(this, [this](AMindPortal& From, double Tall)
	{
		const FVector At = From.GetActorLocation() + From.GetActorForwardVector() * 30.0 + FVector(0.0, 0.0, Tall / 2.0);
		Fx().Burst(TEXT("shade"), At, FVector::UpVector, From.GetColor(), 0.8, Tall * 0.3);
		Fx().Burst(TEXT("mote"), At, FVector::UpVector, From.GetColor(), 0.6, Tall * 0.4);
		Audio().PlayAt(TEXT("portal_step"), At);
	});
}

void UMindPresentation::Hum()
{
	const TArray<TObjectPtr<AMindPortal>>& Gates = UMindHorde::Get(*GetWorld()).GetGates();
	Hums.SetNum(Gates.Num());
	for (int32 Index = 0; Index < Gates.Num(); ++Index)
	{
		TWeakObjectPtr<UAudioComponent>& Sound = Hums[Index];
		if (Gates[Index]->IsOpen() && !Sound.IsValid())
		{
			const FVector At = Gates[Index]->GetActorLocation() + HumPlace;
			Sound = Audio().Loop(TEXT("portal"), 0.0, &At, true);
		}
		else if (!Gates[Index]->IsOpen() && Sound.IsValid())
		{
			// some sozinho e se destrói no fim
			Sound->bAutoDestroy = true;
			Sound->FadeOut(HumFade, 0.0f);
			Sound.Reset();
		}
	}
}

void UMindPresentation::FollowHexes()
{
	UMindHexes& Hexes = *GetWorld()->GetSubsystem<UMindHexes>();
	Hexes.OnCast.AddWeakLambda(this, [this](const FVector& At) { Audio().PlayAt(TEXT("hex_cast"), At); });
	Hexes.OnBurst.AddWeakLambda(this, [this](const FVector& At, bool bLanded)
	{
		MindEffects::HexBurst(Fx(), At);
		Audio().PlayAt(TEXT("hex_hit"), At, bLanded ? 0.0 : -5.0);
	});
	Hexes.OnErupted.AddWeakLambda(this, [this](const FVector& At, double Radius)
	{
		const AMindCameraManager* View = Camera();
		MindEffects::Plague(Fx(), At, Radius, View ? MindMath::YawOf(View->GetCameraLocation() - At) : 0.0);
		Audio().PlayAt(TEXT("hex_plague"), At);
	});
	Hexes.OnShaken.AddWeakLambda(this, [this](const FVector& At) { MindEffects::Shockwave(Fx(), At, UMindHexes::RingReach, 0.62, MindEffects::Color(1.0, 0.42, 0.16)); });
}

void UMindPresentation::HandleWarned(AMindEnemy& From, const FMindEnemyAttack& Attack)
{
	Audio().PlayAt(Voice(From, TEXT("atk")), From.GetTarget().GetTop(), 0.0, IsBoss(From) ? 0.8 : 1.0);
	// brilho na arma: o aviso que se lê de longe
	const FLinearColor Tint = Attack.Kind == EMindHitKind::Heavy || Attack.Area > 0.0f ? MindEffects::Color(1.0, 0.35, 0.15) : MindEffects::Color(1.0, 0.85, 0.6);
	MindEffects::Flare(Fx(), From.GetBone(TEXT("weapon_r")), Tint, 90.0 + 0.5 * From.GetData().Tall, 0.22);
}

void UMindPresentation::HandleStruck(AMindEnemy& From, const FMindEnemyAttack& Attack, const FVector& At)
{
	if (Attack.Summon > 0)
	{
		Audio().PlayAt(TEXT("ork_roar"), From.GetTarget().GetCenter(), BossRoar, BossPitch);
		Fx().Shock({ From.GetTarget().GetCenter(), 700.0, MindEffects::Color(1.0, 0.3, 0.15), 2.4, 0.7 });
		Shake(0.45);
	}
	else if (Attack.Area > 0.0f && Attack.Projectile == EMindProjectile::None)
	{
		MindEffects::Shockwave(Fx(), At, Attack.Area * 1.9, 0.5, MindEffects::Color(1.0, 0.42, 0.16));
		Fx().Burst(TEXT("debris"), At, FVector::UpVector, MindEffects::Color(0.12, 0.11, 0.12), 1.0, Attack.Area * 0.4);
		Audio().PlayAt(TEXT("club_slam"), At, IsBoss(From) ? 2.0 : 0.0);
		Shake(FMath::Clamp(0.62 - FVector::Dist(At, Hero->GetFeet()) * 0.0005, 0.08, 0.6));
		GetWorld()->GetSubsystem<UMindWeather>()->Ripple(At, 1.0);
	}
	else if (Attack.Projectile == EMindProjectile::None)
	{
		UMindProps::Get(*GetWorld()).Strike(At, 90.0, From.GetActorForwardVector() * (IsBig(From) ? 380.0 : 200.0));
	}
}

void UMindPresentation::HandleHeavyStep(AMindEnemy& From)
{
	Audio().PlayAt(From.GetData().Step, From.GetFeet());
	Wet(From.GetFeet(), 0.5);
	const double Near = 1.0 - FVector::Dist(From.GetFeet(), Hero->GetFeet()) / TremorReach;
	if (Near > 0.0)
	{
		Shake(0.05 * Near * From.GetData().Tall / 100.0);
	}
}

void UMindPresentation::Follow(AMindEnemy& Enemy)
{
	Enemy.OnWarned.AddUObject(this, &UMindPresentation::HandleWarned);
	Enemy.OnStruck.AddWeakLambda(this, [this](AMindEnemy& From, const FMindEnemyAttack& Attack, const FVector& At, bool) { HandleStruck(From, Attack, At); });
	Enemy.OnStep.AddUObject(this, &UMindPresentation::HandleHeavyStep);
	Enemy.OnEnraged.AddWeakLambda(this, [this](AMindEnemy& From)
	{
		Audio().PlayAt(TEXT("ork_roar"), From.GetTarget().GetCenter(), 1.0);
		Fx().Shock({ From.GetTarget().GetCenter(), 260.0, MindEffects::Color(1.0, 0.2, 0.1), 1.6, 0.4 });
	});
	Enemy.OnSwung.AddWeakLambda(this, [this](AMindEnemy& From, const FMindEnemyAttack&) { Audio().PlayAt(IsBig(From) ? TEXT("club_swing") : TEXT("blade_swing"), From.GetTarget().GetCenter()); });
	Enemy.OnFell.AddWeakLambda(this, [this](AMindEnemy& From, const FVector& At, double Force)
	{
		MindEffects::BodyFell(Fx(), At, Force, IsBig(From));
		UMindProps::Get(*GetWorld()).Strike(At, 110.0, FVector::UpVector * (IsBig(From) ? 260.0 : 140.0) * Force);
		Audio().PlayAt(IsBig(From) ? TEXT("body_fall_big") : TEXT("body_fall"), At, FMath::Lerp(-8.0, 0.0, Force));
	});
	Enemy.OnCheered.AddWeakLambda(this, [this](AMindEnemy& From) { Audio().PlayAt(IsBig(From) ? FName(TEXT("ork_roar")) : Voice(From, TEXT("spot")), From.GetTarget().GetTop()); });
	Enemy.OnEmerged.AddWeakLambda(this, [this](AMindEnemy& From)
	{
		if (FMath::RandBool())
		{
			Audio().PlayAt(Voice(From, TEXT("spot")), From.GetTarget().GetTop());
		}
	});
	Enemy.OnDied.AddWeakLambda(this, [this](AMindEnemy& From) { Audio().PlayAt(Voice(From, TEXT("die")), From.GetTarget().GetCenter()); });
	Enemy.OnFaded.AddWeakLambda(this, [this](AMindEnemy& From)
	{
		MindEffects::FadeToShade(Fx(), From.GetBone(TEXT("spine_03")), (From.GetBone(TEXT("calf_l")) + From.GetBone(TEXT("calf_r"))) / 2.0, From.GetData().Tall);
		Audio().PlayAt(TEXT("shade"), From.GetRemains());
	});
}

// --- ambiente -----------------------------------------------------------------------------------

void UMindPresentation::StartAmbience()
{
	Fx().OnShock.AddWeakLambda(this, [this](const FMindShock& Shock) { UMindProps::Get(*GetWorld()).Wave(Shock.At, Shock.Radius, Shock.Force, Shock.Time); });
	UMindProps::Get(*GetWorld()).OnKnocked.AddWeakLambda(this, [this](const FVector& At, bool bLoose, double Speed)
	{
		Audio().PlayAt(bLoose ? TEXT("straw") : TEXT("dummy_land"), At, FMath::GetMappedRangeValueClamped(FVector2D(50.0, 450.0), FVector2D(-16.0, -4.0), Speed), bLoose ? 0.85 : 1.2);
	});
	Audio().Loop(TEXT("rain"), -11.0);
	GetWorld()->GetSubsystem<UMindWeather>()->OnStruck.AddWeakLambda(this, [this](double Delay)
	{
		// quanto mais longe, mais tarde e mais baixo
		Later(Delay, [this, Delay] { Audio().Play(TEXT("thunder"), -Delay * 2.5); });
	});
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("chama")))
		{
			const FVector At = It->GetActorLocation();
			Audio().Loop(TEXT("fire"), -5.0, &At);
		}
	}
}

void UMindPresentation::WetHero()
{
	const USkeletalMeshComponent& Body = *Hero->Parts[0];
	int32 Part = 0;
	for (const auto& [Bone, Radius] : { TTuple<FName, double>(TEXT("head"), 13.0), TTuple<FName, double>(TEXT("upperarm_l"), 9.0), TTuple<FName, double>(TEXT("upperarm_r"), 9.0), TTuple<FName, double>(TEXT("neck_01"), 9.0) })
	{
		GetWorld()->GetSubsystem<UMindWeather>()->Wet(Part++, Body.GetSocketLocation(Bone), Radius);
	}
}

void UMindPresentation::ScrapeStone()
{
	const FTransform Blade = Hero->GetBlade();
	const FVector Hilt = Blade.GetTranslation();
	const FVector Tip = Hilt + Blade.GetUnitAxis(EAxis::Z) * Hero->GetBladeReach();
	const bool bSwinging = Hero->IsAttacking() && Hero->Combat().IsWeaponOut() && !Hero->IsMage();
	const FVector Swept = Tip - LastTip;
	const bool bKnown = bBladeWasOut;
	bBladeWasOut = bSwinging;
	LastTip = Tip;
	// só raspa quem passa depressa
	if (!bSwinging || !bKnown || Swept.Size() < 700.0 * GetWorld()->GetDeltaSeconds() || GetWorld()->GetTimeSeconds() < NextScrape)
	{
		return;
	}
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Hilt, Tip, FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		NextScrape = GetWorld()->GetTimeSeconds() + 0.05;
		MindEffects::Scrape(Fx(), Hit.ImpactPoint, Hit.ImpactNormal, Swept.GetSafeNormal());
		Audio().PlayAt(TEXT("ricochet"), Hit.ImpactPoint, -4.0, 0.72);
	}
}

void UMindPresentation::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Hero)
	{
		WetHero();
		ScrapeStone();
		Hum();
		Spells.Update(Fx(), *Hero);
		Magic.Update(Fx(), *Hero);
		Requiem.Update(Fx(), GetWorld()->GetTimeSeconds());
		Eclipse.Update(Fx(), Hero->Eclipse());
	}
}

TStatId UMindPresentation::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindPresentation, STATGROUP_Tickables);
}
