#include "UI/MindScreen.h"

#include "UI/MindPainter.h"

void SMindScreen::Construct(const FArguments& Args)
{
	Draw = Args._Draw;
	Art = MakeShared<FMindArt>();
	ForceVolatile(true);
	SetCanTick(false);
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SMindScreen::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	FMindPainter Painter(*Art, Elements, Geometry, Layer);
	Draw(Painter);
	return Painter.Finish();
}
