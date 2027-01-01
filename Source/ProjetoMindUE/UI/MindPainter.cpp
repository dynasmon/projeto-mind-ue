#include "UI/MindPainter.h"

#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Fx/MindEffects.h"
#include "Layout/Geometry.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "TextureResource.h"

namespace
{
	/** Um pixel entre a borda cheia e o nada. */
	constexpr double Soft = 0.5;

	/** Arquivo e espaço extra entre as letras, em milésimos do corpo. */
	constexpr TPair<const TCHAR*, int32> FontFiles[] = {
		{ TEXT("NewRocker"), 0 }, { TEXT("Grenze-500"), 0 }, { TEXT("Grenze-700"), 0 }, { TEXT("Grenze-700"), 105 },
		{ TEXT("GrenzeGotisch-500"), 0 }, { TEXT("GrenzeGotisch-650"), 0 }, { TEXT("GrenzeGotisch-850"), 0 }, { TEXT("UnifrakturCook"), 0 } };
	static_assert(UE_ARRAY_COUNT(FontFiles) == static_cast<int32>(EMindFont::Count));

	UTexture2D* MakeWhite()
	{
		UTexture2D* Texture = UTexture2D::CreateTransient(4, 4, PF_B8G8R8A8);
		FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
		FMemory::Memset(Mip.BulkData.Lock(LOCK_READ_WRITE), 0xFF, Mip.BulkData.GetBulkDataSize());
		Mip.BulkData.Unlock();
		Texture->UpdateResource();
		return Texture;
	}

	TUniquePtr<FSlateBrush> MakeBrush(UObject* Resource, const FVector2D& Size)
	{
		TUniquePtr<FSlateBrush> Brush = MakeUnique<FSlateBrush>();
		Brush->SetResourceObject(Resource);
		Brush->SetImageSize(FVector2f(Size));
		Brush->DrawAs = ESlateBrushDrawType::Image;
		return Brush;
	}

	/** Os quatro botões de PlayStation, que viram desenho. */
	bool IsSign(const FString& Name) { return Name.Len() == 1 && FCString::Strchr(TEXT("✕○□△"), Name[0]) != nullptr; }

	FSlateFontMeasure& Ruler()
	{
		return *FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	}

	FVector2f Perpendicular(const FVector2f& V)
	{
		return FVector2f(V.Y, -V.X);
	}

	/** Para onde a borda cresce neste ponto do contorno, com o comprimento que mantém a espessura na quina. */
	FVector2f Miter(const FVector2f& Before, const FVector2f& At, const FVector2f& After)
	{
		const FVector2f In = (At - Before).GetSafeNormal();
		const FVector2f Out = (After - At).GetSafeNormal();
		const FVector2f Side = Perpendicular((In + Out).IsNearlyZero() ? Out : In + Out).GetSafeNormal();
		const float Lean = FVector2f::DotProduct(Side, Perpendicular(In.IsNearlyZero() ? Out : In));
		return Side / FMath::Max(FMath::Abs(Lean), 0.4f);
	}
}

// --- peças ---

FMindArt::FMindArt()
{
	for (int32 I = 0; I < UE_ARRAY_COUNT(FontFiles); ++I)
	{
		Fonts[I] = MakeShared<FStandaloneCompositeFont>(NAME_None, FPaths::ProjectContentDir() / TEXT("Mind/UI/Fonts") / FontFiles[I].Key + TEXT(".ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	}
	White = MakeBrush(MakeWhite(), FVector2D(4.0));
}

const FSlateBrush& FMindArt::Get(FName Id)
{
	UTexture2D*& Texture = Textures.FindOrAdd(Id);
	if (!Texture)
	{
		Texture = MindData::Catalog(TEXT("Ui")).Find<UTexture2D>(Id);
		check(Texture);
	}
	TUniquePtr<FSlateBrush>& Brush = Brushes.FindOrAdd(Texture);
	if (!Brush)
	{
		Brush = MakeBrush(Texture, FVector2D(Texture->GetSizeX(), Texture->GetSizeY()));
	}
	return *Brush;
}

const FSlateBrush& FMindArt::Get(UMaterialInstanceDynamic& Material)
{
	TUniquePtr<FSlateBrush>& Brush = Brushes.FindOrAdd(&Material);
	if (!Brush)
	{
		Brush = MakeBrush(&Material, FVector2D(64.0));
	}
	return *Brush;
}

FSlateFontInfo FMindArt::GetFont(EMindFont Font, double Size, double Outline) const
{
	// Slate mede em pontos: 72 por polegada, contra 96 pixels
	FSlateFontInfo Face(Fonts[static_cast<int32>(Font)], Size * 0.75);
	Face.LetterSpacing = FontFiles[static_cast<int32>(Font)].Value;
	Face.OutlineSettings.OutlineSize = FMath::RoundToInt32(Outline);
	return Face;
}

void FMindArt::AddReferencedObjects(FReferenceCollector& Collector)
{
	White->AddReferencedObjects(Collector);
	for (TPair<const void*, TUniquePtr<FSlateBrush>>& Pair : Brushes)
	{
		Pair.Value->AddReferencedObjects(Collector);
	}
}

// --- pintor ---

FMindPainter::FMindPainter(FMindArt& InArt, FSlateWindowElementList& InElements, const FGeometry& InGeometry, int32 InLayer)
	: Art(InArt)
	, Elements(InElements)
	, Geometry(InGeometry)
	, BaseLayer(InLayer)
{
	const FVector2D Size(Geometry.GetLocalSize());
	const double Unit = GetUnit(Size);
	Page = Size / Unit;
	Pixels = Unit * Geometry.GetAccumulatedLayoutTransform().GetScale();
	Screen = Concatenate(FSlateRenderTransform(static_cast<float>(Unit)), Geometry.GetAccumulatedRenderTransform());
}

int32 FMindPainter::Finish()
{
	for (FBatch& Batch : Batches)
	{
		if (Batch.Indices.IsEmpty())
		{
			continue;
		}
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*Batch.Brush);
		if (Handle.IsValid())
		{
			FSlateDrawElement::MakeCustomVerts(Elements, BaseLayer + Batch.Layer, Handle, Batch.Vertices, Batch.Indices, nullptr, 0, 0);
		}
	}
	Batches.Reset();
	return BaseLayer + TopLayer;
}

FMindPainter::FAt::FAt(FMindPainter& InPainter, const FVector2D& At, double Zoom, double Tilt)
	: Painter(InPainter)
	, Before(InPainter.Place)
{
	const float Cos = Zoom * FMath::Cos(FMath::DegreesToRadians(Tilt));
	const float Sin = Zoom * FMath::Sin(FMath::DegreesToRadians(Tilt));
	Painter.Place = Concatenate(FSlateRenderTransform(FMatrix2x2f(Cos, Sin, -Sin, Cos), FVector2f(At)), Before);
}

int32 FMindPainter::Stack(const FBox2f& Area, const FSlateBrush* Brush, int32 Layers)
{
	int32 First = 0;
	for (const FDrawn& Drawn : Done)
	{
		if (Drawn.Area.Intersect(Area))
		{
			First = FMath::Max(First, Brush && Drawn.Brush == Brush ? Drawn.First : Drawn.Last + 1);
		}
	}
	const int32 Last = First + Layers - 1;
	Done.Add({ Area, Brush, First, Last });
	TopLayer = FMath::Max(TopLayer, Last);
	return First;
}

FMindPainter::FBatch& FMindPainter::GetBatch(const FSlateBrush& Brush, const FBox2f& Area)
{
	const int32 Layer = Stack(Area, &Brush);
	if (FBatch* Found = Batches.FindByPredicate([&](const FBatch& Batch) { return Batch.Brush == &Brush && Batch.Layer == Layer; }))
	{
		return *Found;
	}
	FBatch& Batch = Batches.AddDefaulted_GetRef();
	Batch.Brush = &Brush;
	Batch.Layer = Layer;
	return Batch;
}

FVector2f FMindPainter::ToWindow(const FVector2D& Point) const
{
	return Screen.TransformPoint(Place.TransformPoint(FVector2f(Point)));
}

FBox2f FMindPainter::GetArea(const FVector2D& At, const FVector2D& Size) const
{
	FBox2f Area(ForceInit);
	for (const FVector2D& Corner : { At, At + FVector2D(Size.X, 0.0), At + Size, At + FVector2D(0.0, Size.Y) })
	{
		Area += ToWindow(Corner);
	}
	return Area;
}

FColor FMindPainter::Pack(const FLinearColor& Color) const
{
	return Color.CopyWithNewOpacity(Color.A * Alpha).ToFColor(true);
}

void FMindPainter::Quad(FBatch& Batch, const FVector2D& At, const FVector2D& Size, const FVector2D& From, const FVector2D& To, const FLinearColor& First, const FLinearColor& Second, bool bAcross) const
{
	const uint32 Start = Batch.Vertices.Num();
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector2D Corner(I % 2, I / 2);
		Batch.Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(FSlateRenderTransform(), ToWindow(At + Corner * Size), FVector2f(FMath::Lerp(From, To, Corner)), Pack((bAcross ? I % 2 : I / 2) == 0 ? First : Second)));
	}
	Batch.Indices.Append({ Start, Start + 1, Start + 2, Start + 2, Start + 1, Start + 3 });
}

// --- letras ---

double FMindPainter::Measure(const FString& Text, EMindFont Font, double Size) const
{
	return FVector2D(Ruler().Measure(Text, Art.GetFont(Font, Size), Pixels)).X / Pixels;
}

TArray<FString> FMindPainter::Wrap(const FString& Text, EMindFont Font, double Size, double Width) const
{
	TArray<FString> Words;
	Text.ParseIntoArray(Words, TEXT(" "));
	TArray<FString> Lines;
	for (const FString& Word : Words)
	{
		const FString Longer = Lines.IsEmpty() ? Word : Lines.Last() + TEXT(" ") + Word;
		if (Lines.IsEmpty() || Measure(Longer, Font, Size) > Width)
		{
			Lines.Add(Word);
		}
		else
		{
			Lines.Last() = Longer;
		}
	}
	return Lines;
}

void FMindPainter::Write(const FString& Text, const FVector2D& At, const FMindText& Style)
{
	if (Text.IsEmpty() || Style.Color.A * Alpha < 0.004)
	{
		return;
	}
	const FSlateFontInfo Plain = Art.GetFont(Style.Font, Style.Size);
	const FVector2D Size = FVector2D(Ruler().Measure(Text, Plain, Pixels)) / Pixels;
	const double Above = (Ruler().GetMaxCharacterHeight(Plain, Pixels) + Ruler().GetBaseline(Plain, Pixels)) / Pixels;

	FSlateFontInfo Face = Art.GetFont(Style.Font, Style.Size, Style.Outline);
	const double Edge = Face.OutlineSettings.OutlineSize;
	Face.OutlineSettings.OutlineColor = Style.OutlineColor.CopyWithNewOpacity(Style.OutlineColor.A * Style.Color.A * Alpha);
	// o contorno do Slate empurra as letras para a direita
	const FVector2D Corner(At.X - Style.Anchor * Size.X - Edge, At.Y - Above);
	const int32 Layer = Stack(GetArea(Corner - Edge, Size + FVector2D(3.0 * Edge, 2.0 * Edge)), nullptr, Edge > 0.0 ? 2 : 1);

	FSlateRenderTransform Local = Concatenate(FSlateRenderTransform(FVector2f(Corner)), Place, Screen);
	if (Place.GetMatrix().IsIdentity())
	{
		// letras paradas começam num pixel inteiro: ficam nítidas
		const FVector2f Origin(Local.GetTranslation());
		Local = Concatenate(Local, FSlateRenderTransform(FVector2f(FMath::RoundToFloat(Origin.X), FMath::RoundToFloat(Origin.Y)) - Origin));
	}
	const FPaintGeometry Paper(FSlateLayoutTransform(static_cast<float>(Pixels)), Local, FVector2f(Size), true);
	FSlateDrawElement::MakeText(Elements, BaseLayer + Layer, Paper, Text, Face, ESlateDrawEffect::None, Style.Color.CopyWithNewOpacity(Style.Color.A * Alpha));
}

// --- imagens ---

FVector2D FMindPainter::GetSize(FName Id)
{
	return FVector2D(Art.Get(Id).GetImageSize());
}

void FMindPainter::Picture(FName Id, const FVector2D& At, const FVector2D& Size, const FLinearColor& Color, const FVector2D& From, const FVector2D& To)
{
	if (Color.A * Alpha >= 0.004)
	{
		Quad(GetBatch(Art.Get(Id), GetArea(At, Size)), At, Size, From, To, Color, Color);
	}
}

void FMindPainter::Frame(FName Id, const FVector2D& At, const FVector2D& Size, double Corner, double Scale, const FLinearColor& Color)
{
	if (Color.A * Alpha < 0.004)
	{
		return;
	}
	const FSlateBrush& Brush = Art.Get(Id);
	const FVector2D Whole(Brush.GetImageSize());
	const FVector2D Share = FVector2D(Corner * 2.0) / Whole;
	const double Edge = FMath::Min(Corner * Scale, Size.GetMin() * 0.5);
	const double Us[] = { 0.0, Share.X, 1.0 - Share.X, 1.0 };
	const double Vs[] = { 0.0, Share.Y, 1.0 - Share.Y, 1.0 };
	const double Xs[] = { 0.0, Edge, Size.X - Edge, Size.X };
	const double Ys[] = { 0.0, Edge, Size.Y - Edge, Size.Y };
	FBatch& Batch = GetBatch(Brush, GetArea(At, Size));
	for (int32 Y = 0; Y < 3; ++Y)
	{
		for (int32 X = 0; X < 3; ++X)
		{
			const FVector2D Piece(Xs[X + 1] - Xs[X], Ys[Y + 1] - Ys[Y]);
			if ((X != 1 || Y != 1) && Piece.GetMin() > 0.01)
			{
				Quad(Batch, At + FVector2D(Xs[X], Ys[Y]), Piece, FVector2D(Us[X], Vs[Y]), FVector2D(Us[X + 1], Vs[Y + 1]), Color, Color);
			}
		}
	}
}

void FMindPainter::Pane(UMaterialInstanceDynamic& Material, const FVector2D& At, const FVector2D& Size)
{
	const FSlateBrush& Brush = Art.Get(Material);
	const int32 Layer = Stack(GetArea(At, Size), nullptr);
	const FPaintGeometry Paper(FSlateLayoutTransform(static_cast<float>(Pixels)), Concatenate(FSlateRenderTransform(FVector2f(At)), Place, Screen), FVector2f(Size), true);
	FSlateDrawElement::MakeBox(Elements, BaseLayer + Layer, Paper, &Brush, ESlateDrawEffect::None, FLinearColor(1.0f, 1.0f, 1.0f, Alpha));
}

void FMindPainter::Plate(FName Id, const FVector2D& At, const FVector2D& Size, double Corner, double Inset, double Notch, const FLinearColor& Top, const FLinearColor& Bottom, const FLinearColor& Iron)
{
	const FVector2D Low = At + Inset;
	const FVector2D High = At + Size - Inset;
	const FVector2D Corners[] = { Low, { High.X, Low.Y }, High, { Low.X, High.Y } };
	TArray<FVector2D, TInlineAllocator<36>> Rim;
	for (int32 I = 0; I < 4; ++I)
	{
		for (int32 K = 0; K <= 8; ++K)
		{
			const double Angle = UE_DOUBLE_HALF_PI * (1.0 + I - K / 8.0);
			Rim.Add(Corners[I] + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Notch);
		}
	}
	Shape(Rim, [&](const FVector2D& Point) { return FMath::Lerp(Top, Bottom, static_cast<float>((Point.Y - At.Y) / Size.Y)); });
	Frame(Id, At, Size, Corner, 1.0, Iron);
}

void FMindPainter::Panel(const FVector2D& At, const FVector2D& Size, double Opacity, bool bCrest)
{
	Plate(TEXT("panel"), At, Size, 88.0, 8.0, 26.0, MindData::Rules().UiKit.Panel.CopyWithNewOpacity(Opacity), MindEffects::Color(0.075, 0.018, 0.030, Opacity));
	if (bCrest)
	{
		Picture(TEXT("crest"), { At.X + Size.X * 0.5 - 150.0, At.Y - 74.0 }, { 300.0, 100.0 });
	}
}

void FMindPainter::Ornament(const FVector2D& Center, double Reach, bool bBoth)
{
	constexpr double Half = 75.0;
	const FLinearColor Gold = MindData::Rules().UiKit.Gold.CopyWithNewOpacity(0.55f);
	for (const double Side : { 1.0, -1.0 })
	{
		if (Side > 0.0 || bBoth)
		{
			Fade(Center + FVector2D((Half - 6.0) * Side, 0.0), Center + FVector2D(Reach * Side, 0.0), Gold, Gold.CopyWithNewOpacity(0.0f), 1.5);
		}
	}
	Picture(TEXT("rule"), Center - FVector2D(Half, 32.0), { Half * 2.0, 64.0 });
}

void FMindPainter::Blur(double Strength)
{
	const FSlateRect Bounds = Geometry.GetRenderBoundingRect();
	const int32 Layer = Stack(FBox2f(Bounds.GetTopLeft(), Bounds.GetBottomRight()), nullptr);
	// as contas de SBackgroundBlur: metade da resolução para núcleos grandes, e núcleo sempre ímpar
	const double Force = FMath::Max(0.5, Strength * Pixels);
	const int32 Shrink = 2;
	const int32 Kernel = FMath::Clamp(FMath::RoundToInt32(Force * 3.0) / Shrink | 1, 3, 255);
	const FVector2f Size(Bounds.GetSize());
	const FPaintGeometry Paper(Bounds.GetTopLeft(), Bounds.GetSize(), Geometry.GetAccumulatedLayoutTransform().GetScale());
	FSlateDrawElement::MakePostProcessBlur(Elements, BaseLayer + Layer, Paper, FVector4f(Kernel, Force / Shrink, FMath::CeilToFloat(Size.X / Shrink), FMath::CeilToFloat(Size.Y / Shrink)), Shrink);
}

// --- formas ---

void FMindPainter::Fill(const FVector2D& At, const FVector2D& Size, const FLinearColor& Top, const FLinearColor& Bottom)
{
	if (Size.GetMin() > 0.0 && FMath::Max(Top.A, Bottom.A) * Alpha >= 0.004)
	{
		Quad(GetBatch(Art.GetWhite(), GetArea(At, Size)), At, Size, FVector2D(0.5), FVector2D(0.5), Top, Bottom);
	}
}

void FMindPainter::Sweep(const FVector2D& At, const FVector2D& Size, const FLinearColor& Left, const FLinearColor& Right)
{
	Quad(GetBatch(Art.GetWhite(), GetArea(At, Size)), At, Size, FVector2D(0.5), FVector2D(0.5), Left, Right, true);
}

void FMindPainter::Shape(TConstArrayView<FVector2D> Points, TFunctionRef<FLinearColor(const FVector2D&)> Paint)
{
	const int32 Count = Points.Num();
	if (Count < 3)
	{
		return;
	}
	FVector2D Middle = FVector2D::ZeroVector;
	TArray<FVector2f, TInlineAllocator<64>> Rim;
	FBox2f Area(ForceInit);
	for (const FVector2D& Point : Points)
	{
		Middle += Point / Count;
		Area += Rim.Add_GetRef(ToWindow(Point));
	}
	double Turn = 0.0;
	for (int32 I = 0; I < Count; ++I)
	{
		Turn += FVector2f::CrossProduct(Rim[I], Rim[(I + 1) % Count]);
	}
	FBatch& Batch = GetBatch(Art.GetWhite(), Area.ExpandBy(1.0f));
	const auto Add = [&](const FVector2f& At, const FLinearColor& Color)
	{
		Batch.Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(FSlateRenderTransform(), At, FVector2f(0.5f), Pack(Color)));
	};
	const uint32 First = Batch.Vertices.Num();
	Add(ToWindow(Middle), Paint(Middle));
	for (int32 I = 0; I < Count; ++I)
	{
		const FVector2f Out = Miter(Rim[(I + Count - 1) % Count], Rim[I], Rim[(I + 1) % Count]) * (Turn > 0.0 ? Soft : -Soft);
		const FLinearColor Color = Paint(Points[I]);
		Add(Rim[I] - Out, Color);
		Add(Rim[I] + Out, Color.CopyWithNewOpacity(0.0f));
		const uint32 Here = First + 1 + 2 * I;
		const uint32 Next = First + 1 + 2 * ((I + 1) % Count);
		Batch.Indices.Append({ First, Here, Next, Here, Here + 1, Next + 1, Here, Next + 1, Next });
	}
}

void FMindPainter::Lozenge(const FVector2D& At, double Half, double Tall, const FLinearColor& Color)
{
	Shape({ At + FVector2D(0.0, -Tall), At + FVector2D(Half, 0.0), At + FVector2D(0.0, Tall), At + FVector2D(-Half, 0.0) }, Color);
}

void FMindPainter::Line(TConstArrayView<FVector2D> Points, TFunctionRef<FLinearColor(double)> Paint, double Width)
{
	const int32 Count = Points.Num();
	if (Count < 2)
	{
		return;
	}
	TArray<FVector2f, TInlineAllocator<64>> Path;
	FBox2f Area(ForceInit);
	for (const FVector2D& Point : Points)
	{
		Area += Path.Add_GetRef(ToWindow(Point));
	}
	const double Thick = Width * Pixels * Place.GetMatrix().GetScale().GetVector().X;
	const float Core = FMath::Max(0.0, Thick * 0.5 - Soft);
	const float Force = FMath::Min(1.0, Thick);
	const bool bClosed = Points[0].Equals(Points.Last(), 1e-6);
	FBatch& Batch = GetBatch(Art.GetWhite(), Area.ExpandBy(Core + 1.0f));
	const uint32 First = Batch.Vertices.Num();
	for (int32 I = 0; I < Count; ++I)
	{
		const FVector2f& Before = I > 0 ? Path[I - 1] : bClosed ? Path[Count - 2] : Path[0];
		const FVector2f& After = I + 1 < Count ? Path[I + 1] : bClosed ? Path[1] : Path[I];
		const FVector2f Side = I > 0 || bClosed ? Miter(Before, Path[I], After.Equals(Path[I]) ? Path[I] + (Path[I] - Before) : After) : Miter(Path[I], Path[I], After);
		FLinearColor Color = Paint(static_cast<double>(I) / (Count - 1));
		Color.A *= Force;
		const TPair<float, float> Rows[] = { { -Core - 1.0f, 0.0f }, { -Core, 1.0f }, { Core, 1.0f }, { Core + 1.0f, 0.0f } };
		for (const auto& [Offset, Share] : Rows)
		{
			Batch.Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(FSlateRenderTransform(), Path[I] + Side * Offset, FVector2f(0.5f), Pack(Color.CopyWithNewOpacity(Color.A * Share))));
		}
		if (I > 0)
		{
			for (uint32 Row = 0; Row < 3; ++Row)
			{
				const uint32 Here = First + 4 * I + Row;
				Batch.Indices.Append({ Here - 4, Here, Here - 3, Here - 3, Here, Here + 1 });
			}
		}
	}
}

void FMindPainter::Fade(const FVector2D& From, const FVector2D& To, const FLinearColor& Start, const FLinearColor& End, double Width)
{
	Line({ From, To }, [&](double Share) { return FMath::Lerp(Start, End, static_cast<float>(Share)); }, Width);
}

void FMindPainter::Oval(const FVector2D& Center, const FVector2D& Half, TConstArrayView<TPair<double, FLinearColor>> Stops, int32 Parts)
{
	FBatch& Batch = GetBatch(Art.GetWhite(), GetArea(Center - Half, Half * 2.0));
	const uint32 First = Batch.Vertices.Num();
	for (int32 Ring = 0; Ring < Stops.Num(); ++Ring)
	{
		for (int32 I = 0; I < Parts; ++I)
		{
			double Sin, Cos;
			FMath::SinCos(&Sin, &Cos, UE_DOUBLE_TWO_PI * I / Parts);
			Batch.Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(FSlateRenderTransform(), ToWindow(Center + FVector2D(Cos, Sin) * Half * Stops[Ring].Key), FVector2f(0.5f), Pack(Stops[Ring].Value)));
			if (Ring > 0)
			{
				const uint32 Here = First + Ring * Parts + I;
				const uint32 Next = First + Ring * Parts + (I + 1) % Parts;
				Batch.Indices.Append({ Here - Parts, Here, Next, Here - Parts, Next, Next - Parts });
			}
		}
	}
}

void FMindPainter::Shade(const FVector2D& At, const FVector2D& Size, double Force)
{
	const auto Dark = [&](double Opacity) { return MindEffects::Color(0.018, 0.009, 0.013, Opacity * Force); };
	Oval(At + Size * 0.5, Size * 0.5, { { 0.0, Dark(0.74) }, { 0.45, Dark(0.64) }, { 0.75, Dark(0.24) }, { 1.0, Dark(0.0) } });
}

// --- teclas ---

double FMindPainter::GetKeyWidth(const FString& Name, double Size, double Least) const
{
	const FMindUiKitRules& Kit = MindData::Rules().UiKit;
	return Kit.Mouse.Contains(FName(Name)) || Kit.Pad.Contains(Name.Left(1)) || IsSign(Name) ? Least : FMath::Max(Least, Measure(Name, EMindFont::Bold, Size) + 16.0);
}

void FMindPainter::Key(const FString& Name, const FVector2D& At, const FVector2D& Size, double Letter, double Force)
{
	const FMindUiKitRules& Kit = MindData::Rules().UiKit;
	const FVector2D Center = At + Size * 0.5;
	if (const FMindMouseGlyph* Button = Kit.Mouse.Find(FName(Name)))
	{
		Mouse(Center, Size.Y * 0.92, Button->Side, Force);
		return;
	}
	if (Kit.Pad.Contains(Name.Left(1)))
	{
		Pad(Center, Size.Y * 0.92, Name, Force);
		return;
	}
	if (IsSign(Name))
	{
		Sign(Center, Size.Y * 0.92, Name[0], Force);
		return;
	}
	Fill(At + 1.5, Size - 3.0, MindEffects::Color(0.075, 0.055, 0.060, 0.92 * Force), MindEffects::Color(0.030, 0.022, 0.026, 0.92 * Force));
	Frame(TEXT("key"), At, Size, 14.0, 0.72, FLinearColor(1.0f, 1.0f, 1.0f, Force));
	Write(Name, { Center.X, Center.Y + Letter * 0.33 }, { .Font = EMindFont::Bold, .Size = Letter, .Color = Kit.Ivory.CopyWithNewOpacity(Force), .Anchor = 0.5 });
}

void FMindPainter::Mouse(const FVector2D& Center, double Tall, int32 Side, double Force)
{
	const FMindUiKitRules& Kit = MindData::Rules().UiKit;
	const FLinearColor Ink = Kit.Ivory.CopyWithNewOpacity(0.9f * Force);
	const FLinearColor Hot = Kit.CrimsonHot.CopyWithNewOpacity(Force);
	const double Round = Tall * 0.33;
	const double Top = Center.Y - Tall * 0.5;
	const double Middle = Top + Tall * 0.44;
	const FVector2D Up(Center.X, Top + Round);
	const FVector2D Down(Center.X, Center.Y + Tall * 0.5 - Round);
	const auto Around = [&](const FVector2D& At, double Angle) { return At + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Round; };
	TArray<FVector2D, TInlineAllocator<32>> Body;
	for (int32 I = 0; I < 26; ++I)
	{
		Body.Add(I < 13 ? Around(Up, UE_DOUBLE_PI * (1.0 + I / 12.0)) : Around(Down, UE_DOUBLE_PI * (I - 13) / 12.0));
	}
	Shape(Body, MindEffects::Color(0.055, 0.040, 0.045, 0.85 * Force));
	if (Side != 0)
	{
		TArray<FVector2D, TInlineAllocator<16>> Button = { FVector2D(Center.X, Middle) };
		for (int32 I = 0; I < 7; ++I)
		{
			Button.Add(Up + FVector2D(Side * FMath::Sin(UE_DOUBLE_PI * I / 12.0), -FMath::Cos(UE_DOUBLE_PI * I / 12.0)) * Round);
		}
		Button.Add({ Center.X + Side * Round, Middle });
		Shape(Button, Hot);
	}
	Body.Add(FVector2D(Body[0]));
	Line(Body, [&](double) { return Ink; }, 1.5);
	Line({ Center.X - Round, Middle }, { Center.X + Round, Middle }, Ink, 1.2);
	Line({ Center.X, Top }, { Center.X, Middle }, Ink, 1.2);
	if (Side == 0)
	{
		Line({ Center.X, Top + Tall * 0.12 }, { Center.X, Middle - Tall * 0.08 }, Hot, Tall * 0.16);
	}
}

void FMindPainter::Sign(const FVector2D& Center, double Tall, TCHAR Mark, double Force)
{
	const FMindUiKitRules& Kit = MindData::Rules().UiKit;
	const FLinearColor Dark = MindEffects::Color(0.055, 0.040, 0.045, 0.85 * Force);
	const FLinearColor Ink = Kit.Ivory.CopyWithNewOpacity(0.9f * Force);
	const FLinearColor Hot = Kit.CrimsonHot.CopyWithNewOpacity(Force);
	const double Reach = Tall * 0.21;
	const double Thick = Tall * 0.10;
	const auto Ring = [&](double Radius, const FLinearColor& Color, double Width)
	{
		TArray<FVector2D, TInlineAllocator<40>> Path;
		for (int32 I = 0; I <= 32; ++I)
		{
			const double Angle = UE_DOUBLE_TWO_PI * I / 32;
			Path.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		Line(Path, [&](double) { return Color; }, Width);
	};
	Oval(Center, FVector2D(Tall * 0.5), { { 0.0, Dark }, { 1.0, Dark } });
	Ring(Tall * 0.5, Ink, 1.5);
	const auto Corner = [&](double X, double Y) { return Center + FVector2D(X, Y) * Reach; };
	switch (Mark)
	{
	case TEXT('✕'):
		Line(Corner(-1.0, -1.0), Corner(1.0, 1.0), Hot, Thick);
		Line(Corner(1.0, -1.0), Corner(-1.0, 1.0), Hot, Thick);
		break;
	case TEXT('□'):
		Line({ Corner(0.0, -1.0), Corner(1.0, -1.0), Corner(1.0, 1.0), Corner(-1.0, 1.0), Corner(-1.0, -1.0), Corner(0.0, -1.0) }, [&](double) { return Hot; }, Thick);
		break;
	case TEXT('△'):
		Line({ Corner(0.0, 0.85), Corner(-1.1, 0.85), Corner(0.0, -1.1), Corner(1.1, 0.85), Corner(0.0, 0.85) }, [&](double) { return Hot; }, Thick);
		break;
	default:
		Ring(Reach * 1.1, Hot, Thick);
	}
}

void FMindPainter::Pad(const FVector2D& Center, double Tall, const FString& Arrows, double Force)
{
	const FMindUiKitRules& Kit = MindData::Rules().UiKit;
	const FLinearColor Dark = MindEffects::Color(0.055, 0.040, 0.045, 0.85 * Force);
	const double Thin = Tall * 0.16;
	const double Long = Tall * 0.50;
	Fill(Center - FVector2D(Thin, Long), FVector2D(Thin, Long) * 2.0, Dark);
	Fill(Center - FVector2D(Long, Thin), FVector2D(Long, Thin) * 2.0, Dark);
	for (const TCHAR Arrow : Arrows)
	{
		if (const FIntPoint* Step = Kit.Pad.Find(FString(1, &Arrow)))
		{
			const FVector2D Ahead(Step->X, Step->Y);
			const FVector2D Side = FVector2D(-Ahead.Y, Ahead.X) * Thin;
			Shape({ Center + Ahead * Thin * 0.9 + Side, Center + Ahead * Long + Side, Center + Ahead * Long - Side, Center + Ahead * Thin * 0.9 - Side }, Kit.CrimsonHot.CopyWithNewOpacity(Force));
		}
	}
	TArray<FVector2D, TInlineAllocator<16>> Cross;
	for (const FVector2D& Ahead : { FVector2D(0.0, -1.0), FVector2D(1.0, 0.0), FVector2D(0.0, 1.0), FVector2D(-1.0, 0.0) })
	{
		const FVector2D Side(Ahead.Y * Thin, -Ahead.X * Thin);
		Cross.Append({ Center + Ahead * Thin + Side, Center + Ahead * Long + Side, Center + Ahead * Long - Side, Center + Ahead * Thin - Side });
	}
	Cross.Add(FVector2D(Cross[0]));
	Line(Cross, [&](double) { return Kit.Ivory.CopyWithNewOpacity(0.9f * Force); }, 1.5);
}
