#pragma once

#include "Widgets/SLeafWidget.h"

class FMindArt;
class FMindPainter;

/** Folha do tamanho da janela que a interface redesenha inteira a cada quadro. O mouse passa por ela. */
class SMindScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SMindScreen) {}
		SLATE_ARGUMENT(TFunction<void(FMindPainter&)>, Draw)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

private:
	TFunction<void(FMindPainter&)> Draw;
	TSharedPtr<FMindArt> Art;
};
