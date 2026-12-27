#include "Core/MindPresentation.h"

#include "Audio/MindAudio.h"
#include "Combat/MindCombat.h"
#include "Combat/MindDummy.h"
#include "Combat/MindGuns.h"
#include "Combat/MindRequiem.h"
#include "Combat/MindTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/MindHitStop.h"
#include "Core/MindMath.h"
#include "Core/MindStage.h"
#include "Data/MindEnemyData.h"
#include "Data/MindWeaponData.h"
#include "Enemies/MindEnemy.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fx/MindCasings.h"
#include "Fx/MindEffects.h"
#include "Fx/MindFx.h"
#include "GameFramework/PlayerController.h"
#include "Player/MindCameraManager.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"
#include "TimerManager.h"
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
	bool IsBig(const AMindEnemy& Enemy) { return Enemy.GetData().Tall > 180.0f; }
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
	});
	Hero->OnAfterimage.AddWeakLambda(this, [this] { Fx().Ghost(Hero->Parts, MindEffects::Hex(TEXT("6ea8ff")), 0.26); });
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
	Combat.OnWeaponDrawn.AddWeakLambda(this, [this](bool bOut) { Audio().PlayAt(bOut ? TEXT("draw") : TEXT("sheathe"), Hero->GetChest()); });
	Hero->OnEquipped.AddWeakLambda(this, [this](const UMindWeaponData&) { Audio().Play(TEXT("ui_equip")); });
	Hero->Guns().OnShot.AddUObject(this, &UMindPresentation::HandleShot);
	GetWorld()->GetSubsystem<UMindCasings>()->OnLanded.AddWeakLambda(this, [this](const FVector& At) { Audio().PlayAt(TEXT("casing"), At); });
}

void UMindPresentation::HandleSwing(const FMindAttack& Attack)
{
	const FVector Chest = Hero->GetChest();
	Audio().PlayAt(Hero->GetWeapon().SwingSfx, Chest, 0.0, Attack.Kind == EMindHitKind::Heavy ? 0.92 : 1.0);
	if (Attack.Id == TEXT("starter") || Attack.Id == TEXT("spin") || Attack.Id == TEXT("launcher"))
	{
		Audio().PlayAt(Attack.Id, Chest);
	}
	if (Attack.Id == TEXT("starter"))
	{
		Shake(0.0, 3.0);
	}
}

void UMindPresentation::HandleSwingImpact(const FMindAttack& Attack)
{
	const FVector Feet = Hero->GetFeet();
	const FVector Forward = Hero->GetActorForwardVector();
	const FVector At = Feet + FVector(0.0, 0.0, SwingHeight);
	const double Yaw = Hero->GetActorRotation().Yaw;
	const double Radius = Hero->GetWeapon().ArcRadius * Attack.CrescentScale;
	if (Attack.Id == TEXT("wave"))
	{
		Audio().PlayAt(TEXT("wave"), At);
		Shake(0.14);
	}
	else if (Attack.Id == TEXT("spin"))
	{
		// meia volta na inclinação: os arcos correm no sentido da lâmina
		Fx().Crescent(At, Yaw, 185.7, Radius, MindEffects::Hex(TEXT("9ec5ff")), 0.30);
		Fx().Crescent(At, Yaw + 180.0, 174.3, Radius * 1.08, MindEffects::Hex(TEXT("ff5a6f")), 0.34);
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

void UMindPresentation::HandleShot(int32 Side, const FVector& Muzzle, const FMindAim& Aim)
{
	MindEffects::Shot(Fx(), Muzzle, Aim.Point, Aim.bScenery ? &Aim.Normal : nullptr);
	Audio().PlayAt(TEXT("shot"), Muzzle, 0.0, Side == 0 ? 1.0 : 1.06);
	if (Aim.bScenery)
	{
		Audio().PlayAt(TEXT("ricochet"), Aim.Point);
	}
	const FVector Outward = Hero->GetActorRightVector() * (Side == 0 ? -1.0 : 1.0);
	GetWorld()->GetSubsystem<UMindCasings>()->Drop(Muzzle - Hero->GetActorForwardVector() * 18.0,
		Outward * FMath::FRandRange(120.0, 220.0) + FVector(0.0, 0.0, FMath::FRandRange(180.0, 280.0)) + Hero->GetVelocity() * 0.5);
	Shake(0.055);
}

void UMindPresentation::HandleHit(const FMindHit& Hit)
{
	const AMindEnemy* Enemy = Cast<AMindEnemy>(Hit.Target->GetOwner());
	const bool bStrong = Hit.Kind == EMindHitKind::Heavy || Hit.Kind == EMindHitKind::Starter;
	const bool bTick = Hit.Kind == EMindHitKind::Tick;
	const bool bGun = Hit.Kind == EMindHitKind::Gun;
	if (!bTick)
	{
		MindEffects::Impact(Fx(), Hit.Point, Hit.Direction, Hit.Kind, !Enemy);
	}
	else if (FMath::RandBool())
	{
		Fx().Sprite({ TEXT("flare"), Hit.Point, MindEffects::Hex(TEXT("ff5a6f")), 30.0, 90.0, 0.09 });
	}
	if (bStrong)
	{
		UMindStage::Get(*GetWorld()).Punch(1.0, MindEffects::Hex(Hit.Kind == EMindHitKind::Starter ? TEXT("7aa2ff") : TEXT("ff2f42")));
	}
	if (Enemy)
	{
		MindEffects::Wound(Fx(), Hit.Point, Hit.Direction, Enemy->GetFeet(), bStrong, bTick || bGun ? 0.35 : 1.0);
		Audio().PlayAt(bGun ? TEXT("flesh_gun") : bTick ? TEXT("flesh_light") : bStrong || Hero->GetWeapon().bHeavy ? TEXT("flesh_heavy") : TEXT("flesh_blade"), Hit.Point, bTick ? -5.0 : 0.0);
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
	GetWorld()->GetSubsystem<UMindHitStop>()->Stop(Hit.bKilled && Enemy && Enemy->GetData().Threat >= 3 ? 0.15 : Hit.Hitstop);
	Shake(FMath::Clamp(Hit.Shake * 2.1, 0.04, 0.5), Hit.bKilled ? -3.0 : 0.0);
}

void UMindPresentation::FollowSpecial()
{
	Hero->Combat().OnSpecialReady.AddWeakLambda(this, [this]
	{
		Audio().Play(TEXT("special_ready"));
		Fx().Burst(TEXT("mote"), Hero->GetChest(), FVector::UpVector, MindEffects::Hex(TEXT("ff2a40")), 1.0, 60.0);
	});
	Hero->Requiem().OnBeat.AddWeakLambda(this, [this](EMindRequiemBeat Beat, const FVector& From, const FVector& To)
	{
		Requiem.Handle(Fx(), *Hero, Beat, From, To);
		switch (Beat)
		{
		case EMindRequiemBeat::Started:
			Audio().Play(TEXT("requiem_start"));
			Shake(0.0, 8.0);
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
	if (bStrong)
	{
		GetWorld()->GetSubsystem<UMindHitStop>()->Stop(0.07);
	}
	Shake(bStrong ? 0.62 : 0.30);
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

void UMindPresentation::Follow(AMindEnemy& Enemy)
{
	Enemy.OnWarned.AddWeakLambda(this, [this](AMindEnemy& From, const FMindEnemyAttack& Attack)
	{
		Audio().PlayAt(Voice(From, TEXT("atk")), From.GetTarget().GetTop());
		// brilho na arma: o aviso que se lê de longe
		const FLinearColor Tint = Attack.Kind == EMindHitKind::Heavy || Attack.Area > 0.0f ? MindEffects::Color(1.0, 0.35, 0.15) : MindEffects::Color(1.0, 0.85, 0.6);
		MindEffects::Flare(Fx(), From.GetBone(TEXT("weapon_r")), Tint, 90.0 + 0.5 * From.GetData().Tall, 0.22);
	});
	Enemy.OnSwung.AddWeakLambda(this, [this](AMindEnemy& From, const FMindEnemyAttack&) { Audio().PlayAt(IsBig(From) ? TEXT("club_swing") : TEXT("blade_swing"), From.GetTarget().GetCenter()); });
	Enemy.OnFell.AddWeakLambda(this, [this](AMindEnemy& From, const FVector& At, double Force)
	{
		MindEffects::BodyFell(Fx(), At, Force, IsBig(From));
		Audio().PlayAt(IsBig(From) ? TEXT("body_fall_big") : TEXT("body_fall"), At, FMath::Lerp(-8.0, 0.0, Force));
	});
	Enemy.OnCheered.AddWeakLambda(this, [this](AMindEnemy& From) { Audio().PlayAt(Voice(From, TEXT("spot")), From.GetTarget().GetTop()); });
	Enemy.OnEmerged.AddWeakLambda(this, [this](AMindEnemy& From)
	{
		if (FMath::RandBool())
		{
			Audio().PlayAt(Voice(From, TEXT("spot")), From.GetTarget().GetTop());
		}
	});
	Enemy.OnDied.AddWeakLambda(this, [this](AMindEnemy& From)
	{
		Audio().PlayAt(Voice(From, TEXT("die")), From.GetTarget().GetCenter());
		// a sombra se solta quando o corpo já caiu
		Later(0.85, [this, Body = TWeakObjectPtr<AMindEnemy>(&From)]
		{
			if (Body.IsValid() && Body->GetState() == EMindEnemyState::Dead)
			{
				MindEffects::FadeToShade(Fx(), Body->GetFeet(), Body->GetData().Tall);
				Audio().PlayAt(TEXT("shade"), Body->GetFeet());
			}
		});
	});
}

// --- ambiente -----------------------------------------------------------------------------------

void UMindPresentation::StartAmbience()
{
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
	const bool bSwinging = Hero->IsAttacking() && Hero->Combat().IsWeaponOut();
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
		Spells.Update(Fx(), *Hero);
		Requiem.Update(Fx(), GetWorld()->GetTimeSeconds());
	}
}

TStatId UMindPresentation::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindPresentation, STATGROUP_Tickables);
}
