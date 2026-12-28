#pragma once

#include "Data/MindTypes.h"

class UMindFx;

/** Efeitos compostos, com os tamanhos e tempos do original: cada um junta partículas, figuras, luz e marcas. Medidas em cm. */
namespace MindEffects
{
	/** Cor da Godot, em sRGB, para a cor linear dos materiais. */
	FLinearColor Color(double R, double G, double B, double A = 1.0);
	FLinearColor Hex(const TCHAR* Code, double A = 1.0);

	/** O golpe acerta. `bStraw`: o alvo é um boneco de palha, e não carne. `Magic`: a cor do foco do Mago; sem ela, a do tipo de golpe. */
	void Impact(UMindFx& Fx, const FVector& At, const FVector& Direction, EMindHitKind Kind, bool bStraw, const FLinearColor* Magic = nullptr);
	/** Um tiro, do cano até onde ele para. `Normal`: a da pedra atingida; nula se acertou um corpo ou nada. */
	void Shot(UMindFx& Fx, const FVector& From, const FVector& To, const FVector* Normal);
	/** Sangue que voa e, nos golpes fortes, mancha o chão. */
	void Wound(UMindFx& Fx, const FVector& At, const FVector& Direction, const FVector& Ground, bool bStrong, double Amount);
	void GroundSlam(UMindFx& Fx, const FVector& At, const FLinearColor& Tint, double Power);
	/** Pé ou corpo na água da chuva. */
	void Splash(UMindFx& Fx, const FVector& At, double Strength);
	/** Anel de ar do pulo duplo. */
	void AirRing(UMindFx& Fx, const FVector& At);
	void Flare(UMindFx& Fx, const FVector& At, const FLinearColor& Tint, double Size, double Time);
	void DummyLanded(UMindFx& Fx, const FVector& At, double Force);
	void DummyDied(UMindFx& Fx, const FVector& At);
	void DummyBack(UMindFx& Fx, const FVector& At);
	void BodyFell(UMindFx& Fx, const FVector& At, double Force, bool bBig);
	/** O corpo do inimigo se desfaz em sombra. */
	void FadeToShade(UMindFx& Fx, const FVector& Chest, const FVector& Legs, double Tall);
	/** Pancada que racha o chão e solta um anel. */
	void Shockwave(UMindFx& Fx, const FVector& At, double Radius, double Time, const FLinearColor& Tint);
	/** O orbe do xamã se desfaz. */
	void HexBurst(UMindFx& Fx, const FVector& At);
	/** A praga: o chão racha, a coluna sobe e uma assombração sai de dentro dela, encarando `Yaw`. */
	void Plague(UMindFx& Fx, const FVector& At, double Radius, double Yaw);
	/** Aço contra pedra. */
	void Scrape(UMindFx& Fx, const FVector& At, const FVector& Normal, const FVector& Along);
}
