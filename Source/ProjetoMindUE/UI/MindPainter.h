#pragma once

#include "Fonts/SlateFontInfo.h"
#include "Rendering/RenderingCommon.h"
#include "Rendering/SlateRenderTransform.h"
#include "Styling/SlateBrush.h"
#include "UObject/GCObject.h"

class FSlateWindowElementList;
class UMaterialInstanceDynamic;
class UTexture2D;
struct FGeometry;
struct FStandaloneCompositeFont;

enum class EMindFont : uint8
{
	/** Números e o combo. */
	Number,
	Body,
	Bold,
	/** Maiúsculas miúdas, mais espaçadas. */
	Caps,
	/** Títulos, do traço mais fino ao mais cheio. */
	Title,
	Strong,
	Black,
	/** Gótica dos grandes anúncios. */
	Logo,
	Count
};

struct FMindText
{
	EMindFont Font = EMindFont::Body;
	double Size = 26.0;
	FLinearColor Color = FLinearColor::White;
	/** Espessura do contorno escuro em volta das letras. */
	double Outline = 0.0;
	FLinearColor OutlineColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.5f);
	/** 0 começa no ponto, 0,5 centraliza e 1 termina nele. */
	double Anchor = 0.0;
};

/** Letras e peças da interface, prontas para o Slate. Vivem enquanto a tela existir. */
class FMindArt : public FGCObject
{
public:
	FMindArt();

	/** Peça de ferro, ícone ou arma do catálogo `Ui`. */
	const FSlateBrush& Get(FName Id);
	/** O mesmo material com os valores próprios de uma peça: rosácea ou portão. */
	const FSlateBrush& Get(UMaterialInstanceDynamic& Material);
	/** Quadrado branco, para as formas de cor lisa. */
	const FSlateBrush& GetWhite() const { return *White; }
	FSlateFontInfo GetFont(EMindFont Font, double Size, double Outline = 0.0) const;

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("FMindArt"); }

private:
	TSharedPtr<FStandaloneCompositeFont> Fonts[static_cast<int32>(EMindFont::Count)];
	TMap<const void*, TUniquePtr<FSlateBrush>> Brushes;
	TMap<FName, UTexture2D*> Textures;
	TUniquePtr<FSlateBrush> White;
};

/**
 * Desenha a interface por um quadro, em medidas de uma tela de 1920 por 1080, qualquer que seja a janela: nas mais largas sobra dos lados;
 * nas mais quadradas, em cima e embaixo.
 * As camadas são escolhidas sozinhas: o que se sobrepõe fica na ordem do código, e o resto vai junto para a placa de vídeo.
 */
class FMindPainter
{
public:
	FMindPainter(FMindArt& InArt, FSlateWindowElementList& InElements, const FGeometry& InGeometry, int32 InLayer);

	/** Entrega as formas acumuladas. Devolve a camada mais alta usada. */
	int32 Finish();

	/** Pixels por medida numa janela deste tamanho. */
	static double GetUnit(const FVector2D& Size) { return FMath::Max(FMath::Min(Size.X / 1920.0, Size.Y / 1080.0), 1e-3); }
	/** Tamanho da tela: nunca menos que 1920 por 1080. */
	double GetWide() const { return Page.X; }
	double GetTall() const { return Page.Y; }
	/** Quanto descer uma página de 1080 de altura para ela ficar no meio da tela. */
	double GetPageTop() const { return (Page.Y - 1080.0) * 0.5; }
	/** Onde na tela fica um ponto do que está sendo desenhado. */
	FVector2D Locate(const FVector2D& At) const { return FVector2D(Place.TransformPoint(FVector2f(At))); }
	/** Pixels por medida. */
	double GetPixels() const { return Pixels; }

	/** Multiplica a opacidade de tudo o que vier. */
	double Alpha = 1.0;

	/** Enquanto existir, leva o que for desenhado para `At`, com aumento e giro em graus. */
	struct FAt
	{
		FAt(FMindPainter& InPainter, const FVector2D& At, double Zoom = 1.0, double Tilt = 0.0);
		~FAt() { Painter.Place = Before; }

		FMindPainter& Painter;
		FSlateRenderTransform Before;
	};

	// --- letras; `At` fica na linha de base ---
	void Write(const FString& Text, const FVector2D& At, const FMindText& Style);
	double Measure(const FString& Text, EMindFont Font, double Size) const;
	/** Quebra em linhas que cabem na largura. */
	TArray<FString> Wrap(const FString& Text, EMindFont Font, double Size, double Width) const;

	// --- imagens ---
	/** `From` e `To`: o trecho da imagem, de 0 a 1. */
	void Picture(FName Id, const FVector2D& At, const FVector2D& Size, const FLinearColor& Color = FLinearColor::White, const FVector2D& From = FVector2D::ZeroVector, const FVector2D& To = FVector2D::UnitVector);
	FVector2D GetSize(FName Id);
	/** Moldura de ferro em nove partes: os cantos nunca deformam. `Corner`: canto da imagem, que tem o dobro da resolução. */
	void Frame(FName Id, const FVector2D& At, const FVector2D& Size, double Corner, double Scale, const FLinearColor& Color = FLinearColor::White);
	void Pane(UMaterialInstanceDynamic& Material, const FVector2D& At, const FVector2D& Size);
	/** Chapa de cantos côncavos com a moldura por cima. `Inset`: da borda da imagem ao eixo do ferro. `Notch`: raio do canto. */
	void Plate(FName Id, const FVector2D& At, const FVector2D& Size, double Corner, double Inset, double Notch, const FLinearColor& Top, const FLinearColor& Bottom, const FLinearColor& Iron = FLinearColor::White);
	/** Painel escuro de ferro, com ou sem o remate no alto. */
	void Panel(const FVector2D& At, const FVector2D& Size, double Opacity, bool bCrest = true);
	/** Filigrana com rubi e a linha que some até `Reach`: para a direita ou para os dois lados. */
	void Ornament(const FVector2D& Center, double Reach, bool bBoth = false);
	/** Desfoca tudo o que está por trás, na tela inteira. */
	void Blur(double Strength);

	// --- formas; bordas suaves, sem serrilhado ---
	void Fill(const FVector2D& At, const FVector2D& Size, const FLinearColor& Color) { Fill(At, Size, Color, Color); }
	/** Uma cor no alto e outra embaixo. */
	void Fill(const FVector2D& At, const FVector2D& Size, const FLinearColor& Top, const FLinearColor& Bottom);
	/** Uma cor à esquerda e outra à direita. */
	void Sweep(const FVector2D& At, const FVector2D& Size, const FLinearColor& Left, const FLinearColor& Right);
	/** Contorno visível inteiro a partir do meio. `Paint`: a cor de cada ponto. */
	void Shape(TConstArrayView<FVector2D> Points, TFunctionRef<FLinearColor(const FVector2D&)> Paint);
	void Shape(TConstArrayView<FVector2D> Points, const FLinearColor& Color) { Shape(Points, [&](const FVector2D&) { return Color; }); }
	void Lozenge(const FVector2D& At, double Half, double Tall, const FLinearColor& Color);
	void Line(TConstArrayView<FVector2D> Points, TFunctionRef<FLinearColor(double /*de 0 a 1*/)> Paint, double Width);
	void Line(const FVector2D& From, const FVector2D& To, const FLinearColor& Color, double Width) { Fade(From, To, Color, Color, Width); }
	/** Vai de uma cor à outra. */
	void Fade(const FVector2D& From, const FVector2D& To, const FLinearColor& Start, const FLinearColor& End, double Width);
	/** Sombra oval sem borda atrás do texto solto: sem ela as janelas acesas do cenário engolem as letras. */
	void Shade(const FVector2D& At, const FVector2D& Size, double Force = 1.0);
	/** Oval com a cor de cada raio, de 0 no meio a 1 na borda. */
	void Oval(const FVector2D& Center, const FVector2D& Half, TConstArrayView<TPair<double, FLinearColor>> Stops, int32 Parts = 40);

	// --- teclas ---
	/** Largura da tecla com este nome. Botões do mouse, o direcional e os símbolos de PlayStation são desenhos de largura fixa. */
	double GetKeyWidth(const FString& Name, double Size, double Least = 26.0) const;
	void Key(const FString& Name, const FVector2D& At, const FVector2D& Size, double Letter, double Force = 1.0);

private:
	struct FBatch
	{
		const FSlateBrush* Brush = nullptr;
		int32 Layer = 0;
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
	};
	struct FDrawn
	{
		FBox2f Area;
		const FSlateBrush* Brush;
		int32 First;
		int32 Last;
	};

	/** Primeira camada livre sobre tudo o que esta área cobre. Formas da mesma imagem dividem a camada. */
	int32 Stack(const FBox2f& Area, const FSlateBrush* Brush, int32 Layers = 1);
	FBatch& GetBatch(const FSlateBrush& Brush, const FBox2f& Area);
	FVector2f ToWindow(const FVector2D& Point) const;
	FBox2f GetArea(const FVector2D& At, const FVector2D& Size) const;
	FColor Pack(const FLinearColor& Color) const;
	/** Um quadrado de imagem, com os cantos no mundo das medidas. A cor muda de cima para baixo ou, com `bAcross`, da esquerda para a direita. */
	void Quad(FBatch& Batch, const FVector2D& At, const FVector2D& Size, const FVector2D& From, const FVector2D& To, const FLinearColor& First, const FLinearColor& Second, bool bAcross = false) const;
	void Mouse(const FVector2D& Center, double Tall, int32 Side, double Force);
	void Pad(const FVector2D& Center, double Tall, const FString& Arrows, double Force);
	/** Um botão redondo de PlayStation: ✕, ○, □ ou △. */
	void Sign(const FVector2D& Center, double Tall, TCHAR Mark, double Force);

	FMindArt& Art;
	FSlateWindowElementList& Elements;
	const FGeometry& Geometry;
	int32 BaseLayer;
	int32 TopLayer = 0;
	double Pixels = 1.0;
	FVector2D Page = FVector2D(1920.0, 1080.0);
	/** Das medidas para a janela, e o deslocamento em vigor por dentro dela. */
	FSlateRenderTransform Screen;
	FSlateRenderTransform Place;
	TArray<FBatch> Batches;
	TArray<FDrawn> Done;
};
