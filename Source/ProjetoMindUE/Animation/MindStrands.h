#pragma once

#include "Animation/MindPose.h"

/** Como um fio de ossos reage. Rigidez e amortecimento por segundo: iguais em qualquer taxa de quadros. */
struct FMindStrandSettings
{
	/** Força que devolve cada elo à forma do penteado, na raiz e na ponta (1/s²). */
	double RootStiffness = 900.0;
	double TipStiffness = 260.0;
	/** Freio do balanço em relação à cabeça (1/s). */
	double Damping = 14.0;
	/** Freio do ar: é ele que joga o cabelo para trás na corrida (1/s). */
	double AirDrag = 2.2;
	double Gravity = 500.0;
	/** Espessura do fio nas colisões, em cm. */
	double Radius = 2.0;
	/** Comprimento do pedaço que passa do último osso, em cm. */
	double TipLength = 8.0;
	/** Quanto cada fio segura o vizinho à distância em que foi modelado: 0 são mechas soltas, 1 é um pano. */
	double Weave = 0.0;
	/** Quanto do movimento do osso de cima o fio já acompanha sem sentir: 0 é inércia inteira, 1 é nenhuma. */
	double Follow = 0.0;
	/** O mais que um elo dobra em relação ao de cima, em cosseno, no corpo de pé: -1 é livre, 0 é um canto reto. */
	double Fold = -1.0;
};

/** Cápsula presa a um osso, ao longo do eixo Z dele. */
struct FMindBoneCapsule
{
	FCompactPoseBoneIndex Bone = FCompactPoseBoneIndex(INDEX_NONE);
	FVector Center = FVector::ZeroVector;
	double Radius = 0.0;
	double HalfLength = 0.0;
};

/** Mechas de cabelo e abas de roupa: cadeias de ossos com peso, vento e colisão com o corpo. */
class FMindStrands
{
public:
	FMindStrandSettings Settings;
	TArray<FMindBoneCapsule> Capsules;

	void Clear();
	/** Ossos do primeiro ao último da cadeia. */
	void Add(const FBoneContainer& Bones, TConstArrayView<FCompactPoseBoneIndex> Chain);
	/**
	 * Faz dos fios um pano às costas. O corpo só o segura por trás: uma cápsula empurra para o lado mais perto, que num corpo curvado é a barriga.
	 * `Spine`: a coluna, de baixo para cima; o pano pousa à distância em que foi modelado dela, mais a espessura. Chamar com os fios prontos.
	 */
	void Drape(const FBoneContainer& Bones, TConstArrayView<FCompactPoseBoneIndex> Spine);
	/** `Grounds`: o corpo está caído, e esta é a altura do chão embaixo de cada ponta, na ordem de `GetPoints`. Vazio: está de pé, no chão dos pés. */
	void Simulate(FMindPose& Pose, const FTransform& ToWorld, const FVector& Wind, double Delta, TConstArrayView<double> Grounds = {});
	/** A ponta de cada elo no mundo, fio por fio, como ficou no último quadro. */
	TArray<FVector> GetPoints() const { return GetPoints(0.0); }
	/** O mesmo, daqui a tantos segundos, se nada a segurar. */
	TArray<FVector> GetPoints(double Ahead) const;

private:
	struct FStrand
	{
		TArray<FCompactPoseBoneIndex, TInlineAllocator<4>> Bones;
		/** Direção e comprimento de cada elo, no espaço do próprio osso. */
		TArray<FVector, TInlineAllocator<4>> Axes;
		TArray<double, TInlineAllocator<4>> Lengths;
		/** Na malha em descanso: onde o fio nasce e a ponta de cada elo. */
		FVector Origin;
		TArray<FVector, TInlineAllocator<4>> Rests;
		/** Ponta de cada elo, no mundo. */
		TArray<FVector, TInlineAllocator<4>> Points;
		TArray<FVector, TInlineAllocator<4>> Speeds;
		TArray<FVector, TInlineAllocator<4>> OldPoints;
		TArray<FVector, TInlineAllocator<4>> RestPoints;
		/** O mais baixo a que cada ponta chega. */
		TArray<double, TInlineAllocator<4>> Floors;
		FTransform Root;
		/** A parte do movimento da raiz que o fio acompanha neste passo; `Speeds` é medida em relação a ela. */
		FVector Frame = FVector::ZeroVector;
		bool bAwake = false;
	};

	/** O que a pose animada pede de um fio neste quadro. */
	struct FPlay
	{
		TArray<FQuat, TInlineAllocator<4>> Local;
		FTransform From;
		FTransform To;
		bool bMoves = false;
	};

	struct FWorldCapsule
	{
		FVector A;
		FVector B;
		/** Já com a espessura do fio. */
		double Radius;
		/** O único lado para onde empurra; zero: qualquer um. */
		FVector Behind;
	};

	/** Onde o corpo está neste quadro. */
	struct FBody
	{
		TArray<FWorldCapsule, TInlineAllocator<4>> Capsules;
		/** Por onde passa a linha das costas e para onde fica o lado de fora em cada ponto dela. */
		TArray<FVector, TInlineAllocator<8>> Line;
		TArray<FVector, TInlineAllocator<8>> Out;
		double Scale = 1.0;
		bool bFallen = false;
		/** O passo do corpo inteiro, sem o balanço dos ossos. */
		FVector Speed = FVector::ZeroVector;

		void Push(FVector& Point, const FVector& Fallback) const;
		void Hold(FVector& Point) const;
		/** O corpo a caminho de `To`, para os passos menores que o quadro. */
		FBody Toward(const FBody& To, double Share) const;
	};

	/** Um ponto da coluna: o lado de fora no espaço do osso e a que distância o pano pousa. */
	struct FBack
	{
		FCompactPoseBoneIndex Bone;
		FVector Out;
		double Depth;
	};

	/** `Scale`: a escala do corpo no mundo; os comprimentos guardados são os da malha. */
	void Reset(FStrand& Strand, const FTransform& Root, TConstArrayView<FQuat> Local, double Scale) const;
	void Step(FStrand& Strand, TConstArrayView<FQuat> Local, const FBody& Body, const FVector& Wind, double Delta) const;
	/** Assenta no chão a ponta de um elo que passou dele, sem mudar o comprimento. */
	static void Land(FVector& Point, const FVector& Joint, double Length, double Floor);
	/** Puxa as pontas vizinhas de volta à distância e ao lado em que foram modeladas, na trama e nas diagonais: sem elas o pano escorrega inteiro para o lado. */
	void Sew(const FBody& Body);
	/** Para onde o elo pode apontar, sem dobrar mais que o pano deixa em relação ao de cima. */
	FVector Unfold(const FVector& Way, const FVector& Above, const FBody& Body) const;
	/** A velocidade de cada ponta sai de onde ela foi parar, depois de tudo o que a segurou. */
	void Settle(FStrand& Strand, const FVector& From, double Delta) const;

	TArray<FStrand> Strands;
	TArray<FBack> Backs;
	/** O corpo no quadro anterior. */
	FBody Last;
	FVector LastPlace = FVector::ZeroVector;
};
