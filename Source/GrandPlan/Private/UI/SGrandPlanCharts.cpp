#include "UI/SGrandPlanCharts.h"

#include "Fonts/SlateFontInfo.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	// Named ChartRect: a global "Rect" type elsewhere in the build makes a plain "Rect" ambiguous.
	FPaintGeometry ChartRect(const FGeometry& Geometry, float X, float Y, float W, float H)
	{
		return Geometry.ToPaintGeometry(FVector2f(FMath::Max(W, 1.f), FMath::Max(H, 1.f)), FSlateLayoutTransform(FVector2f(X, Y)));
	}
}

void SGrandPlanBarChart::Construct(const FArguments& InArgs)
{
	Values = InArgs._Values;
	Labels = InArgs._Labels;
	Title = InArgs._Title;
	Height = InArgs._Height;
}

FVector2D SGrandPlanBarChart::ComputeDesiredSize(float) const
{
	return FVector2D(420.0, Height);
}

int32 SGrandPlanBarChart::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 9);
	const float Top = 18.f;
	const float Bottom = 16.f;
	const float PlotH = FMath::Max(Size.Y - Top - Bottom, 10.f);

	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, 0.f, 0.f, Size.X, Size.Y), &Brush,
		ESlateDrawEffect::None, FLinearColor(0.10f, 0.11f, 0.14f));
	FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, 6.f, 2.f, Size.X, 14.f), Title, Font,
		ESlateDrawEffect::None, FLinearColor(0.75f, 0.78f, 0.85f));

	if (Values.Num() == 0)
	{
		return LayerId + 1;
	}
	float MaxV = 0.f;
	float MinV = 0.f;
	for (const float V : Values)
	{
		MaxV = FMath::Max(MaxV, V);
		MinV = FMath::Min(MinV, V);
	}
	const float Range = FMath::Max(MaxV - MinV, 1.f);
	const float ZeroY = Top + PlotH * (MaxV / Range);
	const float Slot = Size.X / Values.Num();
	for (int32 Index = 0; Index < Values.Num(); ++Index)
	{
		const float V = Values[Index];
		const float BarH = PlotH * FMath::Abs(V) / Range;
		const float X = Index * Slot + Slot * 0.15f;
		const float Y = V >= 0.f ? ZeroY - BarH : ZeroY;
		const FLinearColor Color = V >= 0.f ? FLinearColor(0.25f, 0.62f, 0.95f) : FLinearColor(0.92f, 0.36f, 0.32f);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, X, Y, Slot * 0.7f, BarH), &Brush, ESlateDrawEffect::None, Color);
		if (Labels.IsValidIndex(Index) && (Values.Num() <= 10 || Index % 5 == 0))
		{
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2, ChartRect(AllottedGeometry, X, Size.Y - Bottom + 2.f, 40.f, 12.f), Labels[Index],
				Font, ESlateDrawEffect::None, FLinearColor(0.55f, 0.58f, 0.64f));
		}
	}
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, ChartRect(AllottedGeometry, 0.f, ZeroY, Size.X, 1.f), &Brush, ESlateDrawEffect::None,
		FLinearColor(0.5f, 0.5f, 0.55f));
	return LayerId + 2;
}

void SGrandPlanCityMap::Construct(const FArguments& InArgs)
{
	Districts = InArgs._Districts;
	Markers = InArgs._Markers;
	for (const FGrandPlanMapDistrict& D : Districts)
	{
		Columns = FMath::Max(Columns, D.X + 1.f);
		Rows = FMath::Max(Rows, D.Y + 1.f);
	}
}

FVector2D SGrandPlanCityMap::ComputeDesiredSize(float) const
{
	return FVector2D(Columns * 170.0, Rows * 130.0);
}

int32 SGrandPlanCityMap::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const float CellW = Size.X / Columns;
	const float CellH = Size.Y / Rows;
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 10);
	const FSlateFontInfo Small = FCoreStyle::GetDefaultFontStyle("Regular", 8);

	for (const FGrandPlanMapDistrict& D : Districts)
	{
		const float Shade = 0.12f + 0.22f * D.Density;
		const FLinearColor Tile(Shade * 0.8f, Shade * 0.9f, Shade * 1.1f);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, D.X * CellW + 3.f, D.Y * CellH + 3.f, CellW - 6.f, CellH - 6.f),
			&Brush, ESlateDrawEffect::None, Tile);
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, D.X * CellW + 10.f, D.Y * CellH + 8.f, CellW, 16.f), D.Name,
			Font, ESlateDrawEffect::None, FLinearColor(0.9f, 0.92f, 0.96f));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, D.X * CellW + 10.f, D.Y * CellH + 24.f, CellW, 14.f),
			FString::Printf(TEXT("rent x%.1f"), D.Rent), Small, ESlateDrawEffect::None, FLinearColor(0.6f, 0.63f, 0.7f));
	}
	for (const FGrandPlanMapMarker& M : Markers)
	{
		const float R = M.bHighlight ? 12.f : 7.f;
		const float CX = M.X * CellW + CellW * 0.5f;
		const float CY = M.Y * CellH + CellH * 0.5f;
		if (M.bHighlight)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, ChartRect(AllottedGeometry, CX - R * 0.5f - 2.f, CY - R * 0.5f - 2.f, R + 4.f, R + 4.f),
				&Brush, ESlateDrawEffect::None, FLinearColor::White);
		}
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3, ChartRect(AllottedGeometry, CX - R * 0.5f, CY - R * 0.5f, R, R), &Brush,
			ESlateDrawEffect::None, M.Color);
	}
	return LayerId + 3;
}
