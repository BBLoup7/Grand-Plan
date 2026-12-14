#include "UI/SGrandPlanCharts.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Rendering/DrawElements.h"
#include "UI/GrandPlanStyle.h"

namespace
{
	// Named ChartRect: a global "Rect" type elsewhere in the build makes a plain "Rect" ambiguous.
	FPaintGeometry ChartRect(const FGeometry& Geometry, float X, float Y, float W, float H)
	{
		return Geometry.ToPaintGeometry(FVector2f(FMath::Max(W, 1.f), FMath::Max(H, 1.f)), FSlateLayoutTransform(FVector2f(X, Y)));
	}

	const FSlateBrush* ChartFill()
	{
		return GPStyle::Brush(GPStyle::EBrush::White);
	}

	const FSlateBrush* ChartRounded()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 3.f);
		return &Brush;
	}

	const FSlateBrush* ChartPanel()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 10.f);
		return &Brush;
	}

	FString ShortValue(float Value, const FString& Prefix)
	{
		const float A = FMath::Abs(Value);
		if (A >= 1000000.f)
		{
			return FString::Printf(TEXT("%s%.1fM"), *Prefix, Value / 1000000.f);
		}
		if (A >= 10000.f)
		{
			return FString::Printf(TEXT("%s%.0fk"), *Prefix, Value / 1000.f);
		}
		if (A >= 1000.f)
		{
			return FString::Printf(TEXT("%s%.1fk"), *Prefix, Value / 1000.f);
		}
		return FString::Printf(TEXT("%s%.0f"), *Prefix, Value);
	}

	void ChartText(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, float X, float Y, const FString& Text, const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeText(Out, Layer, ChartRect(G, X, Y, 400.f, 16.f), Text, Font, ESlateDrawEffect::None, Color);
	}
}

// ---- Bar chart ----------------------------------------------------------------------------

void SGrandPlanBarChart::Construct(const FArguments& InArgs)
{
	Values = InArgs._Values;
	Labels = InArgs._Labels;
	Title = InArgs._Title;
	ValuePrefix = InArgs._ValuePrefix;
	Height = InArgs._Height;
	Color = InArgs._Color;
}

FVector2D SGrandPlanBarChart::ComputeDesiredSize(float) const
{
	return FVector2D(420.0, Height);
}

int32 SGrandPlanBarChart::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const FSlateFontInfo TitleFont = GPStyle::Font(11, true);
	const FSlateFontInfo Small = GPStyle::Font(8);
	const float Left = 14.f;
	const float Right = 14.f;
	const float Top = 34.f;
	const float Bottom = 22.f;
	const float PlotW = FMath::Max(Size.X - Left - Right, 10.f);
	const float PlotH = FMath::Max(Size.Y - Top - Bottom, 10.f);

	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, 0.f, 0.f, Size.X, Size.Y), ChartPanel(), ESlateDrawEffect::None, GPStyle::Surface);
	ChartText(OutDrawElements, LayerId + 1, AllottedGeometry, Left, 10.f, Title, TitleFont, GPStyle::Text);

	if (Values.Num() == 0)
	{
		ChartText(OutDrawElements, LayerId + 1, AllottedGeometry, Left, Top + PlotH * 0.4f, TEXT("No data yet"), Small, GPStyle::Faint);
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

	// Gridlines at the top, middle and zero, with the top value printed.
	for (int32 G = 0; G < 3; ++G)
	{
		const float Y = Top + PlotH * G / 2.f;
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, Left, Y, PlotW, 1.f), ChartFill(), ESlateDrawEffect::None,
			FLinearColor(1.f, 1.f, 1.f, 0.05f));
	}
	const FString MaxText = ShortValue(MaxV, ValuePrefix);
	ChartText(OutDrawElements, LayerId + 2, AllottedGeometry, Size.X - Right - 60.f, 12.f, TEXT("max ") + MaxText, Small, GPStyle::Faint);

	const float Slot = PlotW / Values.Num();
	const float BarW = FMath::Max(Slot * 0.68f, 1.f);
	for (int32 Index = 0; Index < Values.Num(); ++Index)
	{
		const float V = Values[Index];
		const float BarH = PlotH * FMath::Abs(V) / Range;
		const float X = Left + Index * Slot + (Slot - BarW) * 0.5f;
		const float Y = V >= 0.f ? ZeroY - BarH : ZeroY;
		const FLinearColor Fill = V >= 0.f ? Color : GPStyle::Bad;
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, ChartRect(AllottedGeometry, X, Y, BarW, FMath::Max(BarH, 1.f)), BarW > 6.f ? ChartRounded() : ChartFill(),
			ESlateDrawEffect::None, Fill);
		const int32 Every = Values.Num() <= 12 ? 1 : (Values.Num() <= 24 ? 3 : 5);
		if (Labels.IsValidIndex(Index) && Index % Every == 0)
		{
			// Cut the label to what fits in its slot so neighbours never overlap.
			const int32 MaxChars = FMath::Max(2, FMath::FloorToInt(Slot * Every / 5.5f));
			FString Label = Labels[Index];
			if (Label.Len() > MaxChars)
			{
				Label = Label.Left(MaxChars - 1) + TEXT(".");
			}
			ChartText(OutDrawElements, LayerId + 2, AllottedGeometry, Left + Index * Slot, Size.Y - Bottom + 4.f, Label, Small, GPStyle::Faint);
		}
	}
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3, ChartRect(AllottedGeometry, Left, ZeroY, PlotW, 1.f), ChartFill(), ESlateDrawEffect::None,
		FLinearColor(1.f, 1.f, 1.f, 0.25f));
	return LayerId + 3;
}

// ---- Line chart ---------------------------------------------------------------------------

void SGrandPlanLineChart::Construct(const FArguments& InArgs)
{
	Series = InArgs._Series;
	Labels = InArgs._Labels;
	Title = InArgs._Title;
	Suffix = InArgs._Suffix;
	Height = InArgs._Height;
	bNormalize = InArgs._bNormalize;
}

FVector2D SGrandPlanLineChart::ComputeDesiredSize(float) const
{
	return FVector2D(420.0, Height);
}

int32 SGrandPlanLineChart::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const FSlateFontInfo TitleFont = GPStyle::Font(11, true);
	const FSlateFontInfo Small = GPStyle::Font(8);
	const float Left = 14.f;
	const float Right = 14.f;
	const float Top = 36.f;
	const float Bottom = 22.f;
	const float PlotW = FMath::Max(Size.X - Left - Right, 10.f);
	const float PlotH = FMath::Max(Size.Y - Top - Bottom, 10.f);

	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, 0.f, 0.f, Size.X, Size.Y), ChartPanel(), ESlateDrawEffect::None, GPStyle::Surface);
	ChartText(OutDrawElements, LayerId + 1, AllottedGeometry, Left, 10.f, Title, TitleFont, GPStyle::Text);
	for (int32 G = 0; G < 4; ++G)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, Left, Top + PlotH * G / 3.f, PlotW, 1.f), ChartFill(),
			ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, 0.05f));
	}

	// Legend on the title line, right-aligned by estimate.
	float LegendX = Size.X - Right;
	for (int32 S = Series.Num() - 1; S >= 0; --S)
	{
		const FGrandPlanSeries& Line = Series[S];
		FString Text = Line.Name;
		if (Line.Values.Num() > 0 && !bNormalize)
		{
			Text += FString::Printf(TEXT(" %.1f%s"), Line.Values.Last(), *Suffix);
		}
		const float W = 8.f + 6.5f * Text.Len();
		LegendX -= W + 14.f;
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, LegendX, 16.f, 8.f, 3.f), ChartFill(), ESlateDrawEffect::None, Line.Color);
		ChartText(OutDrawElements, LayerId + 1, AllottedGeometry, LegendX + 12.f, 10.f, Text, Small, GPStyle::Muted);
	}

	float GlobalMin = TNumericLimits<float>::Max();
	float GlobalMax = TNumericLimits<float>::Lowest();
	for (const FGrandPlanSeries& Line : Series)
	{
		for (const float V : Line.Values)
		{
			GlobalMin = FMath::Min(GlobalMin, V);
			GlobalMax = FMath::Max(GlobalMax, V);
		}
	}
	if (GlobalMax < GlobalMin)
	{
		return LayerId + 1;
	}

	for (const FGrandPlanSeries& Line : Series)
	{
		const int32 N = Line.Values.Num();
		if (N < 2)
		{
			continue;
		}
		float MinV = GlobalMin;
		float MaxV = GlobalMax;
		if (bNormalize)
		{
			MinV = TNumericLimits<float>::Max();
			MaxV = TNumericLimits<float>::Lowest();
			for (const float V : Line.Values)
			{
				MinV = FMath::Min(MinV, V);
				MaxV = FMath::Max(MaxV, V);
			}
		}
		const float Pad = FMath::Max((MaxV - MinV) * 0.1f, 0.0001f);
		MinV -= Pad;
		MaxV += Pad;
		TArray<FVector2D> Points;
		Points.Reserve(N);
		for (int32 I = 0; I < N; ++I)
		{
			const float X = Left + PlotW * I / (N - 1);
			const float Y = Top + PlotH * (1.f - (Line.Values[I] - MinV) / (MaxV - MinV));
			Points.Add(FVector2D(X, Y));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Line.Color, true, 2.f);
		const FVector2D& End = Points.Last();
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3, ChartRect(AllottedGeometry, static_cast<float>(End.X) - 3.f, static_cast<float>(End.Y) - 3.f, 6.f, 6.f),
			ChartRounded(), ESlateDrawEffect::None, Line.Color);
	}
	if (!bNormalize)
	{
		ChartText(OutDrawElements, LayerId + 2, AllottedGeometry, Left + 2.f, Top - 2.f, FString::Printf(TEXT("%.1f%s"), GlobalMax, *Suffix), Small, GPStyle::Faint);
		ChartText(OutDrawElements, LayerId + 2, AllottedGeometry, Left + 2.f, Top + PlotH - 14.f, FString::Printf(TEXT("%.1f%s"), GlobalMin, *Suffix), Small, GPStyle::Faint);
	}
	const int32 LabelCount = Labels.Num();
	if (LabelCount > 0)
	{
		const int32 Every = FMath::Max(1, LabelCount / 6);
		for (int32 I = 0; I < LabelCount; I += Every)
		{
			const float X = Left + (LabelCount > 1 ? PlotW * I / (LabelCount - 1) : 0.f);
			ChartText(OutDrawElements, LayerId + 2, AllottedGeometry, FMath::Min(X, Size.X - 50.f), Size.Y - Bottom + 4.f, Labels[I], Small, GPStyle::Faint);
		}
	}
	return LayerId + 3;
}

// ---- Meter ----------------------------------------------------------------------------------

void SGrandPlanMeter::Construct(const FArguments& InArgs)
{
	Fraction = InArgs._Fraction;
	Width = InArgs._Width;
	Color = InArgs._Color;
}

FVector2D SGrandPlanMeter::ComputeDesiredSize(float) const
{
	return FVector2D(Width, 6.0);
}

int32 SGrandPlanMeter::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const float F = FMath::Clamp(Fraction.Get(0.f), 0.f, 1.f);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, 0.f, 0.f, Size.X, Size.Y), ChartRounded(), ESlateDrawEffect::None,
		FLinearColor(1.f, 1.f, 1.f, 0.08f));
	if (F > 0.f)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, 0.f, 0.f, FMath::Max(Size.X * F, Size.Y), Size.Y), ChartRounded(),
			ESlateDrawEffect::None, Color);
	}
	return LayerId + 1;
}

// ---- City map -------------------------------------------------------------------------------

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
	return FVector2D(Columns * 190.0, Rows * 150.0);
}

int32 SGrandPlanCityMap::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const float CellW = Size.X / Columns;
	const float CellH = Size.Y / Rows;
	const FSlateFontInfo Font = GPStyle::Font(11, true);
	const FSlateFontInfo Small = GPStyle::Font(8);

	for (const FGrandPlanMapDistrict& D : Districts)
	{
		const FLinearColor Tile = FLinearColor::LerpUsingHSV(GPStyle::Surface, GPStyle::Accent * FLinearColor(0.45f, 0.45f, 0.6f, 1.f), 0.15f + 0.6f * D.Density);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, D.X * CellW + 4.f, D.Y * CellH + 4.f, CellW - 8.f, CellH - 8.f),
			ChartPanel(), ESlateDrawEffect::None, Tile);
		ChartText(OutDrawElements, LayerId + 1, AllottedGeometry, D.X * CellW + 14.f, D.Y * CellH + 12.f, D.Name, Font, FLinearColor::White);
		ChartText(OutDrawElements, LayerId + 1, AllottedGeometry, D.X * CellW + 14.f, D.Y * CellH + 30.f,
			D.Note.IsEmpty() ? FString::Printf(TEXT("rent x%.1f"), D.Rent) : D.Note, Small, GPStyle::Muted);
	}
	for (const FGrandPlanMapMarker& Mk : Markers)
	{
		const float R = Mk.bHighlight ? 12.f : 7.f;
		const float CX = Mk.X * CellW + CellW * 0.5f;
		const float CY = Mk.Y * CellH + CellH * 0.5f;
		if (Mk.bHighlight)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, ChartRect(AllottedGeometry, CX - R * 0.5f - 2.f, CY - R * 0.5f - 2.f, R + 4.f, R + 4.f),
				ChartRounded(), ESlateDrawEffect::None, FLinearColor::White);
		}
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3, ChartRect(AllottedGeometry, CX - R * 0.5f, CY - R * 0.5f, R, R), ChartRounded(),
			ESlateDrawEffect::None, Mk.Color);
	}
	return LayerId + 3;
}
