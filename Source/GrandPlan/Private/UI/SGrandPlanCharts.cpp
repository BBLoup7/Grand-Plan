#include "UI/SGrandPlanCharts.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Rendering/DrawElements.h"
#include "UI/GrandPlanStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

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

	/** A brush whose corners are exactly half the box: Slate draws nothing when the radius is far bigger than the box. */
	const FSlateBrush* ChartOval(float W, float H)
	{
		static TMap<int32, TUniquePtr<FSlateRoundedBoxBrush>> Cache;
		const int32 Key = FMath::Max(1, FMath::RoundToInt(FMath::Min(W, H) * 0.5f));
		TUniquePtr<FSlateRoundedBoxBrush>& Brush = Cache.FindOrAdd(Key);
		if (!Brush.IsValid())
		{
			Brush = MakeUnique<FSlateRoundedBoxBrush>(FLinearColor::White, static_cast<float>(Key));
		}
		return Brush.Get();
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
		if (A >= 10.f)
		{
			return FString::Printf(TEXT("%s%.0f"), *Prefix, Value);
		}
		return FString::Printf(TEXT("%s%.1f"), *Prefix, Value);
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
	const FSlateFontInfo TitleFont = GPStyle::ChartFont(11, true);
	const FSlateFontInfo Small = GPStyle::ChartFont(8);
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
	if (MaxV > 0.f)
	{
		ChartText(OutDrawElements, LayerId + 2, AllottedGeometry, Size.X - Right - 60.f, 12.f, TEXT("max ") + MaxText, Small, GPStyle::Faint);
	}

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
	const FSlateFontInfo TitleFont = GPStyle::ChartFont(11, true);
	const FSlateFontInfo Small = GPStyle::ChartFont(8);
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
	const FSlateFontInfo Font = GPStyle::ChartFont(11, true);
	const FSlateFontInfo Small = GPStyle::ChartFont(8);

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

// ---- Lot map --------------------------------------------------------------------------------

void SGrandPlanLotMap::Construct(const FArguments& InArgs)
{
	Lots = InArgs._Lots;
	Districts = InArgs._Districts;
	Cell = FMath::Max(6.f, InArgs._Cell);
	Columns = FMath::Max(1, InArgs._Columns);
	Rows = FMath::Max(1, InArgs._Rows);
	BlockSide = FMath::Max(1, InArgs._BlockSide);
	OnPick = InArgs._OnPick;
	for (int32 I = 0; I < Lots.Num(); ++I)
	{
		ByCell.Add(Lots[I].GY * Columns + Lots[I].GX, I);
	}
}

float SGrandPlanLotMap::PosOf(int32 Grid) const
{
	// Streets between lots, wider avenues between districts.
	const float Street = 2.f;
	// At least 16 px so the district name (drawn 15 px above its first row) fits at every zoom.
	const float Avenue = FMath::Max(16.f, Cell * 0.45f);
	return Grid * (Cell + Street) + (Grid / BlockSide) * Avenue + Avenue;
}

FVector2D SGrandPlanLotMap::ComputeDesiredSize(float) const
{
	return FVector2D(PosOf(Columns) + 4.f, PosOf(Rows) + 4.f);
}

FReply SGrandPlanLotMap::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2f Local = FVector2f(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	for (int32 GX = 0; GX < Columns; ++GX)
	{
		if (Local.X < PosOf(GX) || Local.X > PosOf(GX) + Cell)
		{
			continue;
		}
		for (int32 GY = 0; GY < Rows; ++GY)
		{
			if (Local.Y >= PosOf(GY) && Local.Y <= PosOf(GY) + Cell)
			{
				if (const int32* Found = ByCell.Find(GY * Columns + GX))
				{
					if (OnPick)
					{
						OnPick(Lots[*Found].Id);
					}
					return FReply::Handled();
				}
			}
		}
	}
	return FReply::Unhandled();
}

int32 SGrandPlanLotMap::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	// Asphalt under everything; lots sit on top like city blocks.
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, 0.f, 0.f, Size.X, Size.Y), ChartPanel(), ESlateDrawEffect::None,
		FLinearColor(0.10f, 0.11f, 0.13f, 1.f));
	// Four calm ground colours: homes, shops (commercial and mixed-use alike), industry, parks.
	static const FLinearColor ZoneColors[] = {
		FLinearColor(0.30f, 0.26f, 0.22f, 1.f), // residential
		FLinearColor(0.17f, 0.24f, 0.36f, 1.f), // commercial
		FLinearColor(0.17f, 0.24f, 0.36f, 1.f), // mixed-use
		FLinearColor(0.26f, 0.25f, 0.20f, 1.f), // industrial
		FLinearColor(0.15f, 0.30f, 0.18f, 1.f)  // park
	};
	const FSlateFontInfo Small = GPStyle::ChartFont(FMath::Clamp(FMath::RoundToInt(Cell * 0.45f), 7, 11), true);
	for (const FGrandPlanLot& L : Lots)
	{
		const float X = PosOf(L.GX);
		const float Y = PosOf(L.GY);
		FLinearColor Base = ZoneColors[FMath::Clamp(L.Zone, 0, 4)];
		if (L.Zone == 0)
		{
			// Denser neighbourhoods read brighter: more homes, more customers.
			Base = FLinearColor::LerpUsingHSV(Base * 0.6f, Base * 1.35f, FMath::Clamp(L.Density, 0.f, 1.f));
			Base.A = 1.f;
		}
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, X, Y, Cell, Cell), ChartRounded(), ESlateDrawEffect::None, Base);
		// Units as small buildings along the lot.
		const int32 N = L.Units.Num();
		if (L.Zone == 0 && Cell >= 14.f)
		{
			// Rows of little houses, more of them where more people live.
			const int32 Houses = FMath::Clamp(FMath::RoundToInt(1.f + L.Density * 3.f), 1, 4);
			const float HS = Cell * 0.22f;
			for (int32 Hh = 0; Hh < Houses; ++Hh)
			{
				const float HX = X + Cell * 0.14f + (Hh % 2) * Cell * 0.42f;
				const float HY = Y + Cell * 0.14f + (Hh / 2) * Cell * 0.42f;
				FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, ChartRect(AllottedGeometry, HX, HY, HS, HS), ChartRounded(), ESlateDrawEffect::None,
					FLinearColor(0.62f, 0.50f, 0.38f, 1.f));
			}
		}
		if (N > 0)
		{
			const float Pad = FMath::Max(1.5f, Cell * 0.1f);
			// Industrial units are warehouses: one wide shed per row. Shops sit two to a row.
			const int32 PerRow = L.Zone == 3 ? 1 : (N <= 2 ? N : 2);
			const int32 RowsN = (N + PerRow - 1) / PerRow;
			const float W = (Cell - Pad * (PerRow + 1)) / PerRow;
			const float H = (Cell - Pad * (RowsN + 1)) / RowsN;
			for (int32 U = 0; U < N; ++U)
			{
				const float UX = X + Pad + (U % PerRow) * (W + Pad);
				const float UY = Y + Pad + (U / PerRow) * (H + Pad);
				FLinearColor C = L.Units[U];
				if (L.UnitBuilding.IsValidIndex(U) && L.UnitBuilding[U])
				{
					C = FLinearColor(0.85f, 0.65f, 0.2f, 0.55f);
				}
				FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, ChartRect(AllottedGeometry, UX, UY, W, H), ChartRounded(), ESlateDrawEffect::None, C);
				if (L.Zone == 3 && H >= 6.f)
				{
					// A roof ridge tells a warehouse from an empty shop unit.
					FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3, ChartRect(AllottedGeometry, UX, UY + H * 0.45f, W, FMath::Max(1.f, H * 0.12f)), ChartPanel(), ESlateDrawEffect::None,
						FLinearColor(0.f, 0.f, 0.f, 0.35f));
				}
			}
		}
		if (L.bDim)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3, ChartRect(AllottedGeometry, X, Y, Cell, Cell), ChartRounded(), ESlateDrawEffect::None, FLinearColor(0.06f, 0.07f, 0.08f, 0.72f));
		}
		auto Outline = [&](const FLinearColor& C, float Thick, int32 Layer)
		{
			TArray<FVector2D> Pts = {FVector2D(X, Y), FVector2D(X + Cell, Y), FVector2D(X + Cell, Y + Cell), FVector2D(X, Y + Cell), FVector2D(X, Y)};
			FSlateDrawElement::MakeLines(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, Thick);
		};
		if (L.bMine)
		{
			Outline(FLinearColor::White, 2.f, LayerId + 3);
		}
		if (L.bMyBusiness)
		{
			Outline(GPStyle::Good, 2.f, LayerId + 3);
		}
		if (L.bMatch)
		{
			Outline(GPStyle::Warn, 2.5f, LayerId + 4);
		}
		if (L.bSelected)
		{
			Outline(GPStyle::Accent, 3.f, LayerId + 4);
		}
		if (L.bForSale && Cell >= 14.f)
		{
			ChartText(OutDrawElements, LayerId + 4, AllottedGeometry, X + Cell - Cell * 0.42f, Y - 1.f, TEXT("$"), Small, GPStyle::Warn);
		}
	}
	// District names on the avenues.
	const FSlateFontInfo Label = GPStyle::ChartFont(10, true);
	for (const FGrandPlanMapDistrict& D : Districts)
	{
		const float X = PosOf(FMath::RoundToInt(D.X) * BlockSide);
		const float Y = PosOf(FMath::RoundToInt(D.Y) * BlockSide);
		ChartText(OutDrawElements, LayerId + 5, AllottedGeometry, X, Y - 15.f, D.Name, Label, FLinearColor(1.f, 1.f, 1.f, 0.85f));
	}
	return LayerId + 5;
}

// ---- Sparkline ------------------------------------------------------------------------------

void SGrandPlanSparkline::Construct(const FArguments& InArgs)
{
	Values = InArgs._Values;
	Width = InArgs._Width;
	Height = InArgs._Height;
}

FVector2D SGrandPlanSparkline::ComputeDesiredSize(float) const
{
	return FVector2D(Width, Height);
}

int32 SGrandPlanSparkline::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const TArray<float> V = Values.Get(TArray<float>());
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	if (V.Num() < 2)
	{
		return LayerId;
	}
	float MinV = 0.f;
	float MaxV = 0.f;
	for (const float X : V)
	{
		MinV = FMath::Min(MinV, X);
		MaxV = FMath::Max(MaxV, X);
	}
	const float Range = FMath::Max(MaxV - MinV, 1.f);
	auto YOf = [&](float X) { return 2.f + (Size.Y - 4.f) * (1.f - (X - MinV) / Range); };
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, 0.f, YOf(0.f), Size.X, 1.f), ChartFill(), ESlateDrawEffect::None,
		FLinearColor(1.f, 1.f, 1.f, 0.15f));
	TArray<FVector2D> Points;
	for (int32 I = 0; I < V.Num(); ++I)
	{
		Points.Add(FVector2D(Size.X * I / (V.Num() - 1), YOf(V[I])));
	}
	const FLinearColor Color = V.Last() >= 0.f ? GPStyle::Good : GPStyle::Bad;
	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, 1.5f);
	const FVector2D& End = Points.Last();
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, ChartRect(AllottedGeometry, static_cast<float>(End.X) - 2.5f, static_cast<float>(End.Y) - 2.5f, 5.f, 5.f),
		ChartRounded(), ESlateDrawEffect::None, Color);
	return LayerId + 2;
}

// ---- Donut ----------------------------------------------------------------------------------

void SGrandPlanDonut::Construct(const FArguments& InArgs)
{
	Fraction = InArgs._Fraction;
	Center = InArgs._Center;
	Size = InArgs._Size;
	Color = InArgs._Color;
}

FVector2D SGrandPlanDonut::ComputeDesiredSize(float) const
{
	return FVector2D(Size, Size);
}

int32 SGrandPlanDonut::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const float F = FMath::Clamp(Fraction.Get(0.f), 0.f, 1.f);
	const FVector2D C(Size * 0.5f, Size * 0.5f);
	const float R = Size * 0.5f - 5.f;
	auto Arc = [&](float From, float To, const FLinearColor& Tint, int32 Layer)
	{
		TArray<FVector2D> Points;
		const int32 Steps = FMath::Max(2, FMath::CeilToInt((To - From) * 48.f));
		for (int32 I = 0; I <= Steps; ++I)
		{
			const float A = (From + (To - From) * I / Steps) * 2.f * PI - PI * 0.5f;
			Points.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
		}
		FSlateDrawElement::MakeLines(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Tint, true, 6.f);
	};
	Arc(0.f, 1.f, FLinearColor(1.f, 1.f, 1.f, 0.08f), LayerId);
	if (F > 0.005f)
	{
		Arc(0.f, F, Color, LayerId + 1);
	}
	const FSlateFontInfo Font = GPStyle::ChartFont(FMath::Max(8, FMath::RoundToInt(Size / 5.f)), true);
	const float TextW = Center.Len() * Size / 9.5f;
	ChartText(OutDrawElements, LayerId + 2, AllottedGeometry, static_cast<float>(C.X) - TextW * 0.5f, static_cast<float>(C.Y) - Size / 7.f, Center, Font, GPStyle::Text);
	return LayerId + 2;
}

// ---- Pie ------------------------------------------------------------------------------------

void SGrandPlanPie::Construct(const FArguments& InArgs)
{
	Values = InArgs._Values;
	Colors = InArgs._Colors;
	Center = InArgs._Center;
	Size = InArgs._Size;
}

FVector2D SGrandPlanPie::ComputeDesiredSize(float) const
{
	return FVector2D(Size, Size);
}

int32 SGrandPlanPie::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	float Total = 0.f;
	for (const float V : Values)
	{
		Total += FMath::Max(0.f, V);
	}
	const FVector2D C(Size * 0.5f, Size * 0.5f);
	const float Thick = Size * 0.22f;
	const float R = Size * 0.5f - Thick * 0.5f - 2.f;
	auto Arc = [&](float From, float To, const FLinearColor& Tint)
	{
		TArray<FVector2D> Points;
		const int32 Steps = FMath::Max(2, FMath::CeilToInt((To - From) * 72.f));
		for (int32 I = 0; I <= Steps; ++I)
		{
			const float A = (From + (To - From) * I / Steps) * 2.f * PI - PI * 0.5f;
			Points.Add(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R);
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Tint, true, Thick);
	};
	if (Total <= 0.f)
	{
		Arc(0.f, 1.f, FLinearColor(1.f, 1.f, 1.f, 0.08f));
	}
	else
	{
		float At = 0.f;
		for (int32 I = 0; I < Values.Num(); ++I)
		{
			const float Part = FMath::Max(0.f, Values[I]) / Total;
			if (Part <= 0.002f)
			{
				continue;
			}
			// A hair of gap between slices keeps them readable.
			Arc(At, At + Part - FMath::Min(0.004f, Part * 0.2f), Colors.IsValidIndex(I) ? Colors[I] : GPStyle::TypeColor(I));
			At += Part;
		}
	}
	if (!Center.IsEmpty())
	{
		const FSlateFontInfo Font = GPStyle::ChartFont(FMath::Max(8, FMath::RoundToInt(Size / 9.f)), true);
		const float TextW = Center.Len() * Size / 17.f;
		ChartText(OutDrawElements, LayerId + 2, AllottedGeometry, static_cast<float>(C.X) - TextW * 0.5f, static_cast<float>(C.Y) - Size / 14.f, Center, Font, GPStyle::Text);
	}
	return LayerId + 2;
}

// ---- Face -----------------------------------------------------------------------------------

void SGrandPlanFace::Construct(const FArguments& InArgs)
{
	Seed = InArgs._Seed;
	Size = InArgs._Size;
	Mood = InArgs._Mood;
}

FVector2D SGrandPlanFace::ComputeDesiredSize(float) const
{
	return FVector2D(Size, Size);
}

int32 SGrandPlanFace::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	FRandomStream Rnd(Seed * 7919 + 17);
	const float S = Size;
	static const FLinearColor Skins[] = {FLinearColor::FromSRGBColor(FColor(255, 224, 196)), FLinearColor::FromSRGBColor(FColor(241, 194, 158)),
		FLinearColor::FromSRGBColor(FColor(224, 172, 128)), FLinearColor::FromSRGBColor(FColor(198, 134, 94)), FLinearColor::FromSRGBColor(FColor(150, 98, 64)),
		FLinearColor::FromSRGBColor(FColor(110, 70, 46))};
	static const FLinearColor Hairs[] = {FLinearColor::FromSRGBColor(FColor(30, 24, 20)), FLinearColor::FromSRGBColor(FColor(70, 46, 30)),
		FLinearColor::FromSRGBColor(FColor(120, 80, 45)), FLinearColor::FromSRGBColor(FColor(200, 160, 90)), FLinearColor::FromSRGBColor(FColor(160, 60, 35)),
		FLinearColor::FromSRGBColor(FColor(175, 175, 180)), FLinearColor::FromSRGBColor(FColor(90, 60, 140))};
	static const FLinearColor Shirts[] = {GPStyle::Accent, GPStyle::Good, GPStyle::Warn, FLinearColor::FromSRGBColor(FColor(170, 130, 255)),
		FLinearColor::FromSRGBColor(FColor(90, 200, 230)), FLinearColor::FromSRGBColor(FColor(230, 110, 140)), FLinearColor::FromSRGBColor(FColor(80, 90, 110))};
	const FLinearColor Skin = Skins[Rnd.RandRange(0, 5)];
	const FLinearColor Hair = Hairs[Rnd.RandRange(0, 6)];
	const FLinearColor Shirt = Shirts[Rnd.RandRange(0, 6)];
	const int32 Style = Rnd.RandRange(0, 5);       // 0 short, 1 long, 2 bald, 3 bun, 4 curly, 5 side part
	const bool bGlasses = Rnd.FRand() < 0.22f;
	const bool bBeard = Rnd.FRand() < 0.18f;
	const float HeadW = S * Rnd.FRandRange(0.44f, 0.52f);
	const float HeadH = S * Rnd.FRandRange(0.52f, 0.6f);
	const float Cx = S * 0.5f;
	const float HeadTop = S * 0.16f;
	const FLinearColor Ink(0.12f, 0.1f, 0.1f, 1.f);
	auto Oval = [&](float X, float Y, float W, float H, const FLinearColor& C, int32 L)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + L, ChartRect(AllottedGeometry, X, Y, W, H), ChartOval(W, H), ESlateDrawEffect::None, C);
	};
	auto Lines = [&](const TArray<FVector2D>& Pts, const FLinearColor& C, float Thick, int32 L)
	{
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + L, AllottedGeometry.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, Thick);
	};
	auto Arc = [&](float X, float Y, float Rx, float Ry, float From, float To, const FLinearColor& C, float Thick, int32 L)
	{
		TArray<FVector2D> Pts;
		for (int32 I = 0; I <= 14; ++I)
		{
			const float A = (From + (To - From) * I / 14.f) * 2.f * PI;
			Pts.Add(FVector2D(X + Rx * FMath::Cos(A), Y + Ry * FMath::Sin(A)));
		}
		Lines(Pts, C, Thick, L);
	};
	// Backdrop and shoulders.
	Oval(0.f, 0.f, S, S, Shirt.CopyWithNewOpacity(0.18f), 0);
	Oval(S * 0.14f, S * 0.78f, S * 0.72f, S * 0.5f, Shirt, 1);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, Cx - S * 0.07f, HeadTop + HeadH * 0.8f, S * 0.14f, S * 0.14f), ChartRounded(), ESlateDrawEffect::None, (Skin * 0.92f).CopyWithNewOpacity(1.f));
	// Long hair sits behind the head.
	if (Style == 1)
	{
		Oval(Cx - HeadW * 0.62f, HeadTop - S * 0.02f, HeadW * 1.24f, HeadH * 1.12f, Hair, 2);
	}
	// Ears, head.
	Oval(Cx - HeadW * 0.56f, HeadTop + HeadH * 0.42f, HeadW * 0.18f, HeadH * 0.2f, (Skin * 0.95f).CopyWithNewOpacity(1.f), 2);
	Oval(Cx + HeadW * 0.38f, HeadTop + HeadH * 0.42f, HeadW * 0.18f, HeadH * 0.2f, (Skin * 0.95f).CopyWithNewOpacity(1.f), 2);
	Oval(Cx - HeadW * 0.5f, HeadTop, HeadW, HeadH, Skin, 3);
	// Hair on top.
	if (Style == 0 || Style == 1 || Style == 5)
	{
		Oval(Cx - HeadW * 0.52f, HeadTop - S * 0.03f, HeadW * 1.04f, HeadH * 0.42f, Hair, 4);
		if (Style == 5)
		{
			Oval(Cx - HeadW * 0.55f, HeadTop + HeadH * 0.05f, HeadW * 0.45f, HeadH * 0.3f, Hair, 4);
		}
	}
	else if (Style == 3)
	{
		Oval(Cx - HeadW * 0.52f, HeadTop - S * 0.02f, HeadW * 1.04f, HeadH * 0.36f, Hair, 4);
		Oval(Cx - S * 0.08f, HeadTop - S * 0.12f, S * 0.16f, S * 0.14f, Hair, 4);
	}
	else if (Style == 4)
	{
		for (int32 K = 0; K < 7; ++K)
		{
			const float A = PI * (1.05f + 0.9f * K / 6.f);
			Oval(Cx + FMath::Cos(A) * HeadW * 0.45f - S * 0.08f, HeadTop + HeadH * 0.28f + FMath::Sin(A) * HeadH * 0.38f - S * 0.08f, S * 0.16f, S * 0.16f, Hair, 4);
		}
	}
	// Beard below the mouth line.
	if (bBeard)
	{
		Oval(Cx - HeadW * 0.42f, HeadTop + HeadH * 0.58f, HeadW * 0.84f, HeadH * 0.44f, Hair, 4);
		Oval(Cx - HeadW * 0.22f, HeadTop + HeadH * 0.66f, HeadW * 0.44f, HeadH * 0.16f, Skin, 5);
	}
	// Eyes, brows, nose, mouth.
	const float EyeY = HeadTop + HeadH * 0.48f;
	const float EyeDx = HeadW * 0.2f;
	const float EyeR = FMath::Max(1.5f, S * 0.035f);
	Oval(Cx - EyeDx - EyeR, EyeY - EyeR, EyeR * 2.f, EyeR * 2.f, Ink, 6);
	Oval(Cx + EyeDx - EyeR, EyeY - EyeR, EyeR * 2.f, EyeR * 2.f, Ink, 6);
	const float BrowY = EyeY - S * 0.075f;
	const float Tilt = (0.5f - Mood) * S * 0.03f;
	Lines({FVector2D(Cx - EyeDx - S * 0.05f, BrowY - Tilt), FVector2D(Cx - EyeDx + S * 0.05f, BrowY + Tilt)}, (Hair * 0.8f).CopyWithNewOpacity(1.f), FMath::Max(1.f, S / 30.f), 6);
	Lines({FVector2D(Cx + EyeDx - S * 0.05f, BrowY + Tilt), FVector2D(Cx + EyeDx + S * 0.05f, BrowY - Tilt)}, (Hair * 0.8f).CopyWithNewOpacity(1.f), FMath::Max(1.f, S / 30.f), 6);
	Lines({FVector2D(Cx, EyeY + S * 0.02f), FVector2D(Cx - S * 0.025f, EyeY + S * 0.08f), FVector2D(Cx + S * 0.01f, EyeY + S * 0.085f)}, (Skin * 0.7f).CopyWithNewOpacity(1.f), FMath::Max(1.f, S / 36.f), 6);
	const float MouthY = HeadTop + HeadH * 0.76f;
	const float Curve = (Mood - 0.4f) * S * 0.08f;
	Lines({FVector2D(Cx - S * 0.08f, MouthY), FVector2D(Cx, MouthY + Curve), FVector2D(Cx + S * 0.08f, MouthY)}, FLinearColor(0.55f, 0.2f, 0.2f, 1.f), FMath::Max(1.2f, S / 26.f), 6);
	if (bGlasses)
	{
		const float Gr = S * 0.075f;
		Arc(Cx - EyeDx, EyeY, Gr, Gr * 0.85f, 0.f, 1.f, Ink, FMath::Max(1.f, S / 34.f), 7);
		Arc(Cx + EyeDx, EyeY, Gr, Gr * 0.85f, 0.f, 1.f, Ink, FMath::Max(1.f, S / 34.f), 7);
		Lines({FVector2D(Cx - EyeDx + Gr, EyeY), FVector2D(Cx + EyeDx - Gr, EyeY)}, Ink, FMath::Max(1.f, S / 34.f), 7);
	}
	return LayerId + 7;
}

// ---- Product icon ---------------------------------------------------------------------------

void SGrandPlanProductIcon::Construct(const FArguments& InArgs)
{
	Name = InArgs._Name.ToLower();
	Size = InArgs._Size;
	Color = InArgs._Color;
}

FVector2D SGrandPlanProductIcon::ComputeDesiredSize(float) const
{
	return FVector2D(Size, Size);
}

int32 SGrandPlanProductIcon::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const float S = Size;
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, 0.f, 0.f, S, S), ChartPanel(), ESlateDrawEffect::None, Color.CopyWithNewOpacity(0.16f));
	const float Thick = FMath::Max(1.5f, S / 15.f);
	auto P = [S](float X, float Y) { return FVector2D(S * (0.18f + 0.64f * X), S * (0.18f + 0.64f * Y)); };
	auto Line = [&](std::initializer_list<FVector2D> Pts)
	{
		TArray<FVector2D> Points(Pts);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Thick);
	};
	auto Circle = [&](float X, float Y, float R, float From = 0.f, float To = 1.f)
	{
		TArray<FVector2D> Points;
		for (int32 I = 0; I <= 20; ++I)
		{
			const float A = (From + (To - From) * I / 20.f) * 2.f * PI;
			Points.Add(P(X + R * FMath::Cos(A), Y + R * FMath::Sin(A)));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Thick);
	};
	auto Has = [this](std::initializer_list<const TCHAR*> Words)
	{
		for (const TCHAR* W : Words)
		{
			if (Name.Contains(W)) return true;
		}
		return false;
	};
	if (Has({TEXT("cut"), TEXT("trim"), TEXT("shave"), TEXT("groom"), TEXT("style"), TEXT("blowout")}))
	{
		Circle(0.2f, 0.78f, 0.15f); Circle(0.55f, 0.78f, 0.15f);
		Line({P(0.3f, 0.66f), P(0.85f, 0.05f)}); Line({P(0.45f, 0.66f), P(0.05f, 0.1f)});
	}
	else if (Has({TEXT("colour"), TEXT("color"), TEXT("dye"), TEXT("polish"), TEXT("ink"), TEXT("paint"), TEXT("tattoo")}))
	{
		Line({P(0.5f, 0.02f), P(0.22f, 0.55f)}); Line({P(0.5f, 0.02f), P(0.78f, 0.55f)}); Circle(0.5f, 0.62f, 0.3f, 0.f, 0.5f);
	}
	else if (Has({TEXT("coffee"), TEXT("espresso"), TEXT("latte"), TEXT("tea"), TEXT("drink"), TEXT("brew")}))
	{
		Line({P(0.12f, 0.3f), P(0.2f, 0.92f), P(0.72f, 0.92f), P(0.8f, 0.3f), P(0.12f, 0.3f)}); Circle(0.88f, 0.55f, 0.13f, -0.25f, 0.25f);
		Line({P(0.35f, 0.18f), P(0.4f, 0.02f)}); Line({P(0.55f, 0.18f), P(0.6f, 0.02f)});
	}
	else if (Has({TEXT("beer"), TEXT("wine"), TEXT("spirit"), TEXT("liquor"), TEXT("pint"), TEXT("cocktail"), TEXT("bottle")}))
	{
		Line({P(0.4f, 0.02f), P(0.6f, 0.02f), P(0.6f, 0.3f), P(0.75f, 0.45f), P(0.75f, 0.98f), P(0.25f, 0.98f), P(0.25f, 0.45f), P(0.4f, 0.3f), P(0.4f, 0.02f)});
	}
	else if (Has({TEXT("bread"), TEXT("loaf"), TEXT("pastr"), TEXT("cake"), TEXT("bake"), TEXT("muffin"), TEXT("croissant"), TEXT("cookie"), TEXT("donut")}))
	{
		Circle(0.5f, 0.6f, 0.42f, 0.5f, 1.f); Line({P(0.08f, 0.6f), P(0.92f, 0.6f)}); Line({P(0.3f, 0.35f), P(0.4f, 0.48f)}); Line({P(0.55f, 0.3f), P(0.65f, 0.44f)});
	}
	else if (Has({TEXT("pizza"), TEXT("slice"), TEXT("meal"), TEXT("food"), TEXT("sandwich"), TEXT("lunch"), TEXT("dinner"), TEXT("catering"), TEXT("burger")}))
	{
		Line({P(0.05f, 0.1f), P(0.95f, 0.1f), P(0.5f, 0.95f), P(0.05f, 0.1f)}); Circle(0.4f, 0.3f, 0.07f); Circle(0.6f, 0.45f, 0.07f);
	}
	else if (Has({TEXT("ice"), TEXT("cone"), TEXT("scoop"), TEXT("gelato"), TEXT("sundae")}))
	{
		Circle(0.5f, 0.32f, 0.28f); Line({P(0.24f, 0.45f), P(0.5f, 0.98f), P(0.76f, 0.45f)});
	}
	else if (Has({TEXT("meat"), TEXT("steak"), TEXT("sausage"), TEXT("chicken"), TEXT("beef"), TEXT("pork")}))
	{
		Circle(0.45f, 0.5f, 0.35f); Circle(0.45f, 0.5f, 0.1f); Line({P(0.75f, 0.7f), P(0.95f, 0.95f)});
	}
	else if (Has({TEXT("flower"), TEXT("bouquet"), TEXT("plant"), TEXT("lawn"), TEXT("garden"), TEXT("landscap"), TEXT("mow")}))
	{
		Line({P(0.5f, 0.98f), P(0.5f, 0.45f)}); Circle(0.5f, 0.28f, 0.16f); Circle(0.3f, 0.3f, 0.1f); Circle(0.7f, 0.3f, 0.1f); Line({P(0.5f, 0.7f), P(0.75f, 0.58f)});
	}
	else if (Has({TEXT("pet"), TEXT("dog"), TEXT("cat"), TEXT("vet"), TEXT("vaccin"), TEXT("animal")}))
	{
		Circle(0.5f, 0.65f, 0.22f); Circle(0.2f, 0.35f, 0.1f); Circle(0.4f, 0.18f, 0.1f); Circle(0.62f, 0.18f, 0.1f); Circle(0.82f, 0.35f, 0.1f);
	}
	else if (Has({TEXT("repair"), TEXT("fix"), TEXT("oil"), TEXT("brake"), TEXT("tire"), TEXT("tune"), TEXT("service"), TEXT("install"), TEXT("tool"), TEXT("hardware")}))
	{
		Circle(0.25f, 0.25f, 0.18f, 0.1f, 0.9f); Line({P(0.38f, 0.38f), P(0.92f, 0.92f)});
	}
	else if (Has({TEXT("wash"), TEXT("clean"), TEXT("laundry"), TEXT("dry"), TEXT("press")}))
	{
		Line({P(0.1f, 0.1f), P(0.9f, 0.1f), P(0.9f, 0.95f), P(0.1f, 0.95f), P(0.1f, 0.1f)}); Circle(0.5f, 0.56f, 0.26f); Line({P(0.2f, 0.24f), P(0.35f, 0.24f)});
	}
	else if (Has({TEXT("book"), TEXT("novel"), TEXT("magazine"), TEXT("print"), TEXT("card"), TEXT("tax"), TEXT("account"), TEXT("filing"), TEXT("bookkeep")}))
	{
		Line({P(0.5f, 0.15f), P(0.05f, 0.05f), P(0.05f, 0.88f), P(0.5f, 0.98f), P(0.95f, 0.88f), P(0.95f, 0.05f), P(0.5f, 0.15f), P(0.5f, 0.98f)});
	}
	else if (Has({TEXT("member"), TEXT("class"), TEXT("session"), TEXT("pass"), TEXT("yoga"), TEXT("train"), TEXT("lesson")}))
	{
		Line({P(0.05f, 0.25f), P(0.95f, 0.25f), P(0.95f, 0.8f), P(0.05f, 0.8f), P(0.05f, 0.25f)}); Line({P(0.65f, 0.25f), P(0.65f, 0.8f)}); Circle(0.32f, 0.52f, 0.12f);
	}
	else if (Has({TEXT("car"), TEXT("move"), TEXT("truck"), TEXT("deliver"), TEXT("bike"), TEXT("tow")}))
	{
		Line({P(0.02f, 0.7f), P(0.02f, 0.4f), P(0.6f, 0.4f), P(0.6f, 0.2f), P(0.85f, 0.2f), P(0.98f, 0.45f), P(0.98f, 0.7f), P(0.02f, 0.7f)}); Circle(0.25f, 0.78f, 0.11f); Circle(0.75f, 0.78f, 0.11f);
	}
	else if (Has({TEXT("phone"), TEXT("screen"), TEXT("battery"), TEXT("device")}))
	{
		Line({P(0.25f, 0.02f), P(0.75f, 0.02f), P(0.75f, 0.98f), P(0.25f, 0.98f), P(0.25f, 0.02f)}); Line({P(0.45f, 0.88f), P(0.55f, 0.88f)});
	}
	else if (Has({TEXT("care"), TEXT("child"), TEXT("kid"), TEXT("day")}))
	{
		Circle(0.5f, 0.22f, 0.16f); Line({P(0.5f, 0.38f), P(0.5f, 0.7f)}); Line({P(0.2f, 0.5f), P(0.8f, 0.5f)}); Line({P(0.5f, 0.7f), P(0.3f, 0.98f)}); Line({P(0.5f, 0.7f), P(0.7f, 0.98f)});
	}
	else if (Has({TEXT("listing"), TEXT("sale"), TEXT("rent"), TEXT("home"), TEXT("house")}))
	{
		Line({P(0.05f, 0.5f), P(0.5f, 0.08f), P(0.95f, 0.5f)}); Line({P(0.18f, 0.4f), P(0.18f, 0.95f), P(0.82f, 0.95f), P(0.82f, 0.4f)}); Line({P(0.42f, 0.95f), P(0.42f, 0.68f), P(0.58f, 0.68f), P(0.58f, 0.95f)});
	}
	else
	{
		// A shopping bag for everything else.
		Line({P(0.1f, 0.3f), P(0.9f, 0.3f), P(0.82f, 0.98f), P(0.18f, 0.98f), P(0.1f, 0.3f)}); Circle(0.5f, 0.3f, 0.2f, 0.5f, 1.f);
	}
	return LayerId + 1;
}

// ---- Type icon ------------------------------------------------------------------------------

void SGrandPlanTypeIcon::Construct(const FArguments& InArgs)
{
	TypeId = InArgs._TypeId;
	Size = InArgs._Size;
	Color = InArgs._Color;
}

FVector2D SGrandPlanTypeIcon::ComputeDesiredSize(float) const
{
	return FVector2D(Size, Size);
}

int32 SGrandPlanTypeIcon::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const float S = Size;
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, 0.f, 0.f, S, S), ChartPanel(), ESlateDrawEffect::None,
		Color.CopyWithNewOpacity(0.18f));
	const float Thick = FMath::Max(1.5f, S / 16.f);
	// Glyphs are drawn in a 0..1 box inset inside the tile.
	auto P = [S](float X, float Y) { return FVector2D(S * (0.2f + 0.6f * X), S * (0.2f + 0.6f * Y)); };
	auto Line = [&](std::initializer_list<FVector2D> Pts)
	{
		TArray<FVector2D> Points(Pts);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Thick);
	};
	auto Circle = [&](float X, float Y, float R, float From = 0.f, float To = 1.f)
	{
		TArray<FVector2D> Points;
		for (int32 I = 0; I <= 20; ++I)
		{
			const float A = (From + (To - From) * I / 20.f) * 2.f * PI;
			Points.Add(P(X + R * FMath::Cos(A), Y + R * FMath::Sin(A)));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Thick);
	};

	const FString& T = TypeId;
	// Interface glyphs (menu, headings, tiles) share the same pen.
	if (T == TEXT("ui_info"))
	{
		Circle(0.5f, 0.5f, 0.48f);
		Line({P(0.5f, 0.45f), P(0.5f, 0.78f)});
		Line({P(0.5f, 0.22f), P(0.5f, 0.28f)});
	}
	else if (T == TEXT("ui_sun"))
	{
		Circle(0.5f, 0.5f, 0.2f);
		Line({P(0.5f, 0.f), P(0.5f, 0.15f)});
		Line({P(0.5f, 0.85f), P(0.5f, 1.f)});
		Line({P(0.f, 0.5f), P(0.15f, 0.5f)});
		Line({P(0.85f, 0.5f), P(1.f, 0.5f)});
		Line({P(0.15f, 0.15f), P(0.25f, 0.25f)});
		Line({P(0.75f, 0.75f), P(0.85f, 0.85f)});
		Line({P(0.85f, 0.15f), P(0.75f, 0.25f)});
		Line({P(0.25f, 0.75f), P(0.15f, 0.85f)});
	}
	else if (T == TEXT("ui_mail"))
	{
		Line({P(0.f, 0.2f), P(1.f, 0.2f), P(1.f, 0.85f), P(0.f, 0.85f), P(0.f, 0.2f)});
		Line({P(0.f, 0.2f), P(0.5f, 0.55f), P(1.f, 0.2f)});
	}
	else if (T == TEXT("ui_news"))
	{
		Line({P(0.f, 0.1f), P(0.85f, 0.1f), P(0.85f, 0.95f), P(0.f, 0.95f), P(0.f, 0.1f)});
		Line({P(0.85f, 0.35f), P(1.f, 0.35f), P(1.f, 0.95f), P(0.85f, 0.95f)});
		Line({P(0.15f, 0.3f), P(0.7f, 0.3f)});
		Line({P(0.15f, 0.5f), P(0.7f, 0.5f)});
		Line({P(0.15f, 0.7f), P(0.5f, 0.7f)});
	}
	else if (T == TEXT("ui_store"))
	{
		Line({P(0.f, 0.35f), P(1.f, 0.35f), P(1.f, 1.f), P(0.f, 1.f), P(0.f, 0.35f)});
		Line({P(0.f, 0.35f), P(0.15f, 0.f), P(0.85f, 0.f), P(1.f, 0.35f)});
		Line({P(0.4f, 1.f), P(0.4f, 0.6f), P(0.6f, 0.6f), P(0.6f, 1.f)});
	}
	else if (T == TEXT("ui_box"))
	{
		Line({P(0.f, 0.3f), P(0.5f, 0.05f), P(1.f, 0.3f), P(1.f, 0.8f), P(0.5f, 1.f), P(0.f, 0.8f), P(0.f, 0.3f)});
		Line({P(0.f, 0.3f), P(0.5f, 0.55f), P(1.f, 0.3f)});
		Line({P(0.5f, 0.55f), P(0.5f, 1.f)});
	}
	else if (T == TEXT("ui_people"))
	{
		Circle(0.35f, 0.25f, 0.15f);
		Line({P(0.05f, 0.95f), P(0.1f, 0.6f), P(0.6f, 0.6f), P(0.65f, 0.95f)});
		Circle(0.75f, 0.3f, 0.12f);
		Line({P(0.7f, 0.6f), P(0.95f, 0.62f), P(1.f, 0.9f)});
	}
	else if (T == TEXT("ui_chart"))
	{
		Line({P(0.f, 0.f), P(0.f, 1.f), P(1.f, 1.f)});
		Line({P(0.2f, 0.8f), P(0.2f, 0.55f)});
		Line({P(0.45f, 0.8f), P(0.45f, 0.35f)});
		Line({P(0.7f, 0.8f), P(0.7f, 0.15f)});
	}
	else if (T == TEXT("ui_trend"))
	{
		Line({P(0.f, 0.85f), P(0.35f, 0.5f), P(0.55f, 0.65f), P(1.f, 0.15f)});
		Line({P(0.72f, 0.15f), P(1.f, 0.15f), P(1.f, 0.42f)});
	}
	else if (T == TEXT("ui_trend_down"))
	{
		Line({P(0.f, 0.15f), P(0.35f, 0.5f), P(0.55f, 0.35f), P(1.f, 0.85f)});
		Line({P(0.72f, 0.85f), P(1.f, 0.85f), P(1.f, 0.58f)});
	}
	else if (T == TEXT("ui_megaphone"))
	{
		Line({P(0.f, 0.38f), P(0.25f, 0.38f), P(0.85f, 0.05f), P(0.85f, 0.95f), P(0.25f, 0.62f), P(0.f, 0.62f), P(0.f, 0.38f)});
		Line({P(0.25f, 0.62f), P(0.35f, 0.95f)});
		Line({P(0.95f, 0.4f), P(0.95f, 0.6f)});
	}
	else if (T == TEXT("ui_bank"))
	{
		Line({P(0.f, 0.3f), P(0.5f, 0.f), P(1.f, 0.3f), P(0.f, 0.3f)});
		Line({P(0.15f, 0.4f), P(0.15f, 0.85f)});
		Line({P(0.38f, 0.4f), P(0.38f, 0.85f)});
		Line({P(0.62f, 0.4f), P(0.62f, 0.85f)});
		Line({P(0.85f, 0.4f), P(0.85f, 0.85f)});
		Line({P(0.f, 0.95f), P(1.f, 0.95f)});
	}
	else if (T == TEXT("ui_map"))
	{
		Line({P(0.f, 0.15f), P(0.33f, 0.f), P(0.66f, 0.15f), P(1.f, 0.f), P(1.f, 0.85f), P(0.66f, 1.f), P(0.33f, 0.85f), P(0.f, 1.f), P(0.f, 0.15f)});
		Line({P(0.33f, 0.f), P(0.33f, 0.85f)});
		Line({P(0.66f, 0.15f), P(0.66f, 1.f)});
	}
	else if (T == TEXT("ui_factory"))
	{
		Line({P(0.f, 1.f), P(0.f, 0.45f), P(0.33f, 0.25f), P(0.33f, 0.45f), P(0.66f, 0.25f), P(0.66f, 0.45f), P(0.8f, 0.45f), P(0.8f, 0.f), P(0.95f, 0.f), P(0.95f, 1.f), P(0.f, 1.f)});
	}
	else if (T == TEXT("ui_list"))
	{
		Circle(0.08f, 0.15f, 0.06f);
		Circle(0.08f, 0.5f, 0.06f);
		Circle(0.08f, 0.85f, 0.06f);
		Line({P(0.3f, 0.15f), P(1.f, 0.15f)});
		Line({P(0.3f, 0.5f), P(1.f, 0.5f)});
		Line({P(0.3f, 0.85f), P(1.f, 0.85f)});
	}
	else if (T == TEXT("ui_globe"))
	{
		Circle(0.5f, 0.5f, 0.48f);
		Line({P(0.02f, 0.5f), P(0.98f, 0.5f)});
		Circle(0.5f, 0.5f, 0.2f, 0.25f, 0.75f);
		Circle(0.5f, 0.5f, 0.2f, -0.25f, 0.25f);
	}
	else if (T == TEXT("ui_wrench") || T == TEXT("ui_gear"))
	{
		Circle(0.5f, 0.5f, 0.22f);
		Circle(0.5f, 0.5f, 0.42f);
		Line({P(0.5f, 0.f), P(0.5f, 0.12f)});
		Line({P(0.5f, 0.88f), P(0.5f, 1.f)});
		Line({P(0.f, 0.5f), P(0.12f, 0.5f)});
		Line({P(0.88f, 0.5f), P(1.f, 0.5f)});
	}
	else if (T == TEXT("ui_coin"))
	{
		Circle(0.5f, 0.5f, 0.45f);
		Line({P(0.62f, 0.3f), P(0.42f, 0.3f), P(0.36f, 0.42f), P(0.62f, 0.56f), P(0.58f, 0.7f), P(0.36f, 0.7f)});
		Line({P(0.5f, 0.18f), P(0.5f, 0.82f)});
	}
	else if (T == TEXT("ui_card"))
	{
		Line({P(0.f, 0.15f), P(1.f, 0.15f), P(1.f, 0.85f), P(0.f, 0.85f), P(0.f, 0.15f)});
		Line({P(0.f, 0.35f), P(1.f, 0.35f)});
		Line({P(0.12f, 0.65f), P(0.4f, 0.65f)});
	}
	else if (T == TEXT("ui_clock"))
	{
		Circle(0.5f, 0.5f, 0.46f);
		Line({P(0.5f, 0.2f), P(0.5f, 0.5f), P(0.72f, 0.62f)});
	}
	else if (T == TEXT("ui_star"))
	{
		Line({P(0.5f, 0.f), P(0.62f, 0.35f), P(1.f, 0.38f), P(0.7f, 0.6f), P(0.8f, 1.f), P(0.5f, 0.78f), P(0.2f, 1.f), P(0.3f, 0.6f), P(0.f, 0.38f), P(0.38f, 0.35f), P(0.5f, 0.f)});
	}
	else if (T == TEXT("ui_heart"))
	{
		Circle(0.3f, 0.32f, 0.22f, 0.5f, 1.f);
		Circle(0.7f, 0.32f, 0.22f, 0.5f, 1.f);
		Line({P(0.08f, 0.32f), P(0.5f, 0.95f), P(0.92f, 0.32f)});
	}
	else if (T == TEXT("ui_target"))
	{
		Circle(0.5f, 0.5f, 0.46f);
		Circle(0.5f, 0.5f, 0.26f);
		Circle(0.5f, 0.5f, 0.06f);
	}
	else if (T == TEXT("salon") || T == TEXT("barber"))
	{
		// Scissors.
		Circle(0.2f, 0.8f, 0.15f);
		Circle(0.8f, 0.8f, 0.15f);
		Line({P(0.3f, 0.68f), P(0.85f, 0.0f)});
		Line({P(0.7f, 0.68f), P(0.15f, 0.0f)});
		if (T == TEXT("barber"))
		{
			Line({P(0.5f, 0.0f), P(0.5f, 0.15f)});
		}
	}
	else if (T == TEXT("cafe"))
	{
		// Cup with steam.
		Line({P(0.1f, 0.4f), P(0.2f, 1.f), P(0.7f, 1.f), P(0.8f, 0.4f), P(0.1f, 0.4f)});
		Circle(0.85f, 0.6f, 0.13f, -0.25f, 0.25f);
		Line({P(0.35f, 0.25f), P(0.3f, 0.1f), P(0.35f, 0.f)});
		Line({P(0.55f, 0.25f), P(0.5f, 0.1f), P(0.55f, 0.f)});
	}
	else if (T == TEXT("store"))
	{
		// Shopping basket.
		Line({P(0.f, 0.4f), P(1.f, 0.4f), P(0.85f, 1.f), P(0.15f, 1.f), P(0.f, 0.4f)});
		Line({P(0.25f, 0.4f), P(0.45f, 0.f)});
		Line({P(0.75f, 0.4f), P(0.55f, 0.f)});
		Line({P(0.5f, 0.55f), P(0.5f, 0.85f)});
	}
	else if (T == TEXT("nails"))
	{
		// Polish bottle.
		Line({P(0.2f, 0.45f), P(0.8f, 0.45f), P(0.8f, 1.f), P(0.2f, 1.f), P(0.2f, 0.45f)});
		Line({P(0.38f, 0.45f), P(0.38f, 0.f), P(0.62f, 0.f), P(0.62f, 0.45f)});
	}
	else if (T == TEXT("bakery"))
	{
		// Loaf with score marks.
		Circle(0.5f, 0.75f, 0.5f, 0.5f, 1.f);
		Line({P(0.f, 0.75f), P(1.f, 0.75f)});
		Line({P(0.3f, 0.45f), P(0.4f, 0.6f)});
		Line({P(0.55f, 0.4f), P(0.65f, 0.55f)});
	}
	else if (T == TEXT("pizzeria"))
	{
		// Slice.
		Line({P(0.5f, 1.f), P(0.f, 0.1f), P(1.f, 0.1f), P(0.5f, 1.f)});
		Circle(0.45f, 0.35f, 0.07f);
		Circle(0.6f, 0.6f, 0.06f);
	}
	else if (T == TEXT("pub"))
	{
		// Beer mug.
		Line({P(0.1f, 0.15f), P(0.7f, 0.15f), P(0.7f, 1.f), P(0.1f, 1.f), P(0.1f, 0.15f)});
		Line({P(0.7f, 0.35f), P(0.95f, 0.35f), P(0.95f, 0.75f), P(0.7f, 0.75f)});
		Line({P(0.3f, 0.35f), P(0.3f, 0.85f)});
		Line({P(0.5f, 0.35f), P(0.5f, 0.85f)});
	}
	else if (T == TEXT("drycleaner"))
	{
		// Hanger.
		Circle(0.5f, 0.12f, 0.1f, 0.5f, 1.25f);
		Line({P(0.5f, 0.22f), P(0.5f, 0.35f), P(1.f, 0.85f), P(0.f, 0.85f), P(0.5f, 0.35f)});
	}
	else if (T == TEXT("florist"))
	{
		// Flower.
		Circle(0.5f, 0.3f, 0.1f);
		Circle(0.5f, 0.08f, 0.1f);
		Circle(0.72f, 0.3f, 0.1f);
		Circle(0.28f, 0.3f, 0.1f);
		Line({P(0.5f, 0.42f), P(0.5f, 1.f)});
		Line({P(0.5f, 0.75f), P(0.75f, 0.6f)});
	}
	else if (T == TEXT("gym"))
	{
		// Dumbbell.
		Line({P(0.2f, 0.5f), P(0.8f, 0.5f)});
		Line({P(0.15f, 0.2f), P(0.15f, 0.8f)});
		Line({P(0.03f, 0.32f), P(0.03f, 0.68f)});
		Line({P(0.85f, 0.2f), P(0.85f, 0.8f)});
		Line({P(0.97f, 0.32f), P(0.97f, 0.68f)});
	}
	else if (T == TEXT("realestate"))
	{
		// House with a key.
		Line({P(0.f, 0.45f), P(0.5f, 0.f), P(1.f, 0.45f)});
		Line({P(0.12f, 0.35f), P(0.12f, 1.f), P(0.88f, 1.f), P(0.88f, 0.35f)});
		Line({P(0.4f, 1.f), P(0.4f, 0.65f), P(0.6f, 0.65f), P(0.6f, 1.f)});
	}
	else if (T == TEXT("liquor"))
	{
		// Wine bottle.
		Line({P(0.42f, 0.f), P(0.58f, 0.f), P(0.58f, 0.3f), P(0.72f, 0.45f), P(0.72f, 1.f), P(0.28f, 1.f), P(0.28f, 0.45f), P(0.42f, 0.3f), P(0.42f, 0.f)});
		Line({P(0.28f, 0.6f), P(0.72f, 0.6f)});
	}
	else if (T == TEXT("petstore"))
	{
		// Paw print.
		Circle(0.5f, 0.7f, 0.22f);
		Circle(0.2f, 0.35f, 0.09f);
		Circle(0.4f, 0.15f, 0.09f);
		Circle(0.6f, 0.15f, 0.09f);
		Circle(0.8f, 0.35f, 0.09f);
	}
	else if (T == TEXT("moving"))
	{
		// Truck.
		Line({P(0.f, 0.2f), P(0.62f, 0.2f), P(0.62f, 0.8f), P(0.f, 0.8f), P(0.f, 0.2f)});
		Line({P(0.62f, 0.4f), P(0.85f, 0.4f), P(1.f, 0.6f), P(1.f, 0.8f), P(0.62f, 0.8f)});
		Circle(0.2f, 0.9f, 0.09f);
		Circle(0.8f, 0.9f, 0.09f);
	}
	else if (T == TEXT("hardware"))
	{
		// Hammer.
		Line({P(0.1f, 0.1f), P(0.7f, 0.1f), P(0.7f, 0.3f), P(0.1f, 0.3f), P(0.1f, 0.1f)});
		Line({P(0.4f, 0.3f), P(0.4f, 1.f), P(0.55f, 1.f), P(0.55f, 0.3f)});
	}
	else if (T == TEXT("autorepair"))
	{
		// Wrench.
		Circle(0.22f, 0.22f, 0.18f);
		Line({P(0.35f, 0.35f), P(0.95f, 0.95f)});
		Line({P(0.3f, 0.42f), P(0.88f, 1.f)});
	}
	else if (T == TEXT("laundromat"))
	{
		// Washing machine.
		Line({P(0.1f, 0.f), P(0.9f, 0.f), P(0.9f, 1.f), P(0.1f, 1.f), P(0.1f, 0.f)});
		Line({P(0.1f, 0.22f), P(0.9f, 0.22f)});
		Circle(0.5f, 0.6f, 0.24f);
	}
	else if (T == TEXT("carwash"))
	{
		// Car under water drops.
		Line({P(0.f, 0.85f), P(0.f, 0.65f), P(0.2f, 0.45f), P(0.8f, 0.45f), P(1.f, 0.65f), P(1.f, 0.85f), P(0.f, 0.85f)});
		Circle(0.22f, 0.92f, 0.08f);
		Circle(0.78f, 0.92f, 0.08f);
		Line({P(0.3f, 0.05f), P(0.3f, 0.22f)});
		Line({P(0.5f, 0.f), P(0.5f, 0.18f)});
		Line({P(0.7f, 0.05f), P(0.7f, 0.22f)});
	}
	else if (T == TEXT("tattoo"))
	{
		// Tattoo machine needle and a drop of ink.
		Line({P(0.15f, 0.15f), P(0.55f, 0.15f), P(0.55f, 0.45f), P(0.15f, 0.45f), P(0.15f, 0.15f)});
		Line({P(0.35f, 0.45f), P(0.35f, 0.75f), P(0.35f, 1.f)});
		Circle(0.78f, 0.75f, 0.12f);
		Line({P(0.78f, 0.45f), P(0.68f, 0.68f)});
		Line({P(0.78f, 0.45f), P(0.88f, 0.68f)});
	}
	else if (T == TEXT("bookstore"))
	{
		// Open book.
		Line({P(0.5f, 0.2f), P(0.5f, 0.95f)});
		Line({P(0.5f, 0.2f), P(0.f, 0.1f), P(0.f, 0.85f), P(0.5f, 0.95f)});
		Line({P(0.5f, 0.2f), P(1.f, 0.1f), P(1.f, 0.85f), P(0.5f, 0.95f)});
	}
	else if (T == TEXT("cleaning"))
	{
		// Spray bottle.
		Line({P(0.3f, 0.4f), P(0.75f, 0.4f), P(0.8f, 1.f), P(0.25f, 1.f), P(0.3f, 0.4f)});
		Line({P(0.4f, 0.4f), P(0.4f, 0.15f), P(0.7f, 0.15f), P(0.7f, 0.4f)});
		Line({P(0.4f, 0.15f), P(0.1f, 0.15f)});
		Line({P(0.05f, 0.05f), P(0.f, 0.f)});
		Line({P(0.05f, 0.25f), P(0.f, 0.3f)});
	}
	else if (T == TEXT("landscaping"))
	{
		// Tree.
		Circle(0.5f, 0.35f, 0.32f);
		Line({P(0.5f, 0.67f), P(0.5f, 1.f)});
		Line({P(0.2f, 1.f), P(0.8f, 1.f)});
	}
	else if (T == TEXT("catering"))
	{
		// Cloche on a tray.
		Circle(0.5f, 0.75f, 0.42f, 0.5f, 1.f);
		Line({P(0.f, 0.78f), P(1.f, 0.78f)});
		Circle(0.5f, 0.25f, 0.06f);
		Line({P(0.1f, 0.92f), P(0.9f, 0.92f)});
	}
	else if (T == TEXT("printshop"))
	{
		// Printer with a sheet.
		Line({P(0.25f, 0.f), P(0.75f, 0.f), P(0.75f, 0.3f)});
		Line({P(0.25f, 0.f), P(0.25f, 0.3f)});
		Line({P(0.f, 0.3f), P(1.f, 0.3f), P(1.f, 0.72f), P(0.f, 0.72f), P(0.f, 0.3f)});
		Line({P(0.25f, 0.6f), P(0.25f, 1.f), P(0.75f, 1.f), P(0.75f, 0.6f)});
	}
	else if (T == TEXT("roastery"))
	{
		// Coffee bean.
		Circle(0.5f, 0.5f, 0.42f);
		Line({P(0.35f, 0.15f), P(0.55f, 0.4f), P(0.45f, 0.6f), P(0.65f, 0.85f)});
	}
	else if (T == TEXT("brewery"))
	{
		// Beer glass with foam.
		Line({P(0.2f, 0.2f), P(0.7f, 0.2f), P(0.65f, 1.f), P(0.25f, 1.f), P(0.2f, 0.2f)});
		Circle(0.33f, 0.15f, 0.12f, 0.5f, 1.f);
		Circle(0.57f, 0.15f, 0.12f, 0.5f, 1.f);
		Line({P(0.7f, 0.35f), P(0.92f, 0.35f), P(0.92f, 0.7f), P(0.68f, 0.7f)});
	}
	else if (T == TEXT("icecream"))
	{
		// Cone and scoop.
		Circle(0.5f, 0.3f, 0.28f);
		Line({P(0.22f, 0.45f), P(0.5f, 1.f), P(0.78f, 0.45f)});
		Line({P(0.35f, 0.62f), P(0.62f, 0.55f)});
	}
	else if (T == TEXT("daycare"))
	{
		// Building blocks.
		Line({P(0.f, 0.55f), P(0.45f, 0.55f), P(0.45f, 1.f), P(0.f, 1.f), P(0.f, 0.55f)});
		Line({P(0.55f, 0.55f), P(1.f, 0.55f), P(1.f, 1.f), P(0.55f, 1.f), P(0.55f, 0.55f)});
		Line({P(0.27f, 0.1f), P(0.72f, 0.1f), P(0.72f, 0.55f), P(0.27f, 0.55f), P(0.27f, 0.1f)});
	}
	else if (T == TEXT("vet"))
	{
		// Paw print.
		Circle(0.5f, 0.7f, 0.22f);
		Circle(0.18f, 0.38f, 0.1f);
		Circle(0.38f, 0.18f, 0.1f);
		Circle(0.62f, 0.18f, 0.1f);
		Circle(0.82f, 0.38f, 0.1f);
	}
	else if (T == TEXT("yoga"))
	{
		// Figure in a pose.
		Circle(0.5f, 0.12f, 0.1f);
		Line({P(0.5f, 0.24f), P(0.5f, 0.65f)});
		Line({P(0.1f, 0.35f), P(0.5f, 0.4f), P(0.9f, 0.35f)});
		Line({P(0.15f, 1.f), P(0.5f, 0.65f), P(0.85f, 1.f)});
	}
	else if (T == TEXT("phonerepair"))
	{
		// Phone and a wrench.
		Line({P(0.15f, 0.f), P(0.6f, 0.f), P(0.6f, 1.f), P(0.15f, 1.f), P(0.15f, 0.f)});
		Line({P(0.3f, 0.88f), P(0.45f, 0.88f)});
		Line({P(0.65f, 0.75f), P(1.f, 0.4f)});
		Circle(0.92f, 0.32f, 0.1f);
	}
	else if (T == TEXT("butcher"))
	{
		// Cleaver.
		Line({P(0.05f, 0.15f), P(0.7f, 0.15f), P(0.7f, 0.6f), P(0.05f, 0.6f), P(0.05f, 0.15f)});
		Line({P(0.7f, 0.35f), P(1.f, 0.35f)});
		Circle(0.2f, 0.3f, 0.05f);
	}
	else if (T == TEXT("bikeshop"))
	{
		// Bicycle.
		Circle(0.2f, 0.7f, 0.2f);
		Circle(0.8f, 0.7f, 0.2f);
		Line({P(0.2f, 0.7f), P(0.42f, 0.35f), P(0.75f, 0.35f), P(0.8f, 0.7f)});
		Line({P(0.42f, 0.35f), P(0.5f, 0.7f), P(0.75f, 0.35f)});
		Line({P(0.38f, 0.25f), P(0.5f, 0.25f)});
	}
	else if (T == TEXT("accounting"))
	{
		// Calculator.
		Line({P(0.15f, 0.f), P(0.85f, 0.f), P(0.85f, 1.f), P(0.15f, 1.f), P(0.15f, 0.f)});
		Line({P(0.28f, 0.12f), P(0.72f, 0.12f), P(0.72f, 0.32f), P(0.28f, 0.32f), P(0.28f, 0.12f)});
		Circle(0.33f, 0.55f, 0.05f);
		Circle(0.5f, 0.55f, 0.05f);
		Circle(0.67f, 0.55f, 0.05f);
		Circle(0.33f, 0.78f, 0.05f);
		Circle(0.5f, 0.78f, 0.05f);
		Circle(0.67f, 0.78f, 0.05f);
	}
	else
	{
		// Storefront.
		Line({P(0.f, 0.35f), P(1.f, 0.35f), P(1.f, 1.f), P(0.f, 1.f), P(0.f, 0.35f)});
		Line({P(0.f, 0.35f), P(0.15f, 0.f), P(0.85f, 0.f), P(1.f, 0.35f)});
		Line({P(0.4f, 1.f), P(0.4f, 0.6f), P(0.6f, 0.6f), P(0.6f, 1.f)});
	}
	return LayerId + 1;
}

// ---- Heatmap --------------------------------------------------------------------------------

void SGrandPlanHeatmap::Construct(const FArguments& InArgs)
{
	Values = InArgs._Values;
	RowLabels = InArgs._RowLabels;
	ColumnLabels = InArgs._ColumnLabels;
	Title = InArgs._Title;
	Rows = FMath::Max(1, InArgs._Rows);
	Columns = FMath::Max(1, InArgs._Columns);
	Color = InArgs._Color;
}

FVector2D SGrandPlanHeatmap::ComputeDesiredSize(float) const
{
	return FVector2D(480.0, 40.0 + Rows * 20.0 + 18.0);
}

int32 SGrandPlanHeatmap::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const FSlateFontInfo Small = GPStyle::ChartFont(8);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, 0.f, 0.f, Size.X, Size.Y), ChartPanel(), ESlateDrawEffect::None, GPStyle::Surface);
	ChartText(OutDrawElements, LayerId + 1, AllottedGeometry, 14.f, 10.f, Title, GPStyle::ChartFont(11, true), GPStyle::Text);
	const float Left = 50.f;
	const float Top = 36.f;
	const float CellW = (Size.X - Left - 14.f) / Columns;
	const float CellH = (Size.Y - Top - 20.f) / Rows;
	float MaxV = 0.f;
	for (const float V : Values)
	{
		MaxV = FMath::Max(MaxV, V);
	}
	for (int32 R = 0; R < Rows; ++R)
	{
		if (RowLabels.IsValidIndex(R))
		{
			ChartText(OutDrawElements, LayerId + 1, AllottedGeometry, 14.f, Top + R * CellH + CellH * 0.5f - 7.f, RowLabels[R], Small, GPStyle::Faint);
		}
		for (int32 C = 0; C < Columns; ++C)
		{
			const int32 Index = R * Columns + C;
			const float V = Values.IsValidIndex(Index) ? Values[Index] : 0.f;
			const float A = MaxV > 0.f ? 0.06f + 0.94f * (V / MaxV) : 0.06f;
			const FLinearColor Tint = V > 0.f ? Color.CopyWithNewOpacity(A) : FLinearColor(1.f, 1.f, 1.f, 0.03f);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, Left + C * CellW + 1.f, Top + R * CellH + 1.f, CellW - 2.f, CellH - 2.f),
				ChartRounded(), ESlateDrawEffect::None, Tint);
		}
	}
	const int32 Every = Columns > 12 ? 3 : 1;
	for (int32 C = 0; C < Columns; C += Every)
	{
		if (ColumnLabels.IsValidIndex(C))
		{
			ChartText(OutDrawElements, LayerId + 1, AllottedGeometry, Left + C * CellW, Size.Y - 18.f, ColumnLabels[C], Small, GPStyle::Faint);
		}
	}
	return LayerId + 1;
}

// ---- Range bar ------------------------------------------------------------------------------

void SGrandPlanRangeBar::Construct(const FArguments& InArgs)
{
	Lo = FMath::Clamp(InArgs._Lo, 0.f, 1.f);
	Hi = FMath::Clamp(InArgs._Hi, Lo, 1.f);
	Width = InArgs._Width;
	Color = InArgs._Color;
}

FVector2D SGrandPlanRangeBar::ComputeDesiredSize(float) const
{
	return FVector2D(Width, 10.0);
}

int32 SGrandPlanRangeBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, ChartRect(AllottedGeometry, 0.f, 2.f, Size.X, Size.Y - 4.f), ChartRounded(), ESlateDrawEffect::None,
		FLinearColor(1.f, 1.f, 1.f, 0.07f));
	for (int32 T = 1; T < 4; ++T)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, ChartRect(AllottedGeometry, Size.X * T / 4.f, 0.f, 1.f, Size.Y), ChartFill(), ESlateDrawEffect::None,
			FLinearColor(1.f, 1.f, 1.f, 0.1f));
	}
	// Narrow ranges read as solid knowledge; wide ones stay faint.
	const float Known = 1.f - (Hi - Lo);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, ChartRect(AllottedGeometry, Size.X * Lo, 1.f, FMath::Max(Size.X * (Hi - Lo), 3.f), Size.Y - 2.f), ChartRounded(),
		ESlateDrawEffect::None, Color.CopyWithNewOpacity(0.25f + 0.75f * Known));
	return LayerId + 2;
}

TSharedRef<SWidget> GPPieWithLegend(const TArray<FString>& Labels, const TArray<float>& Values, const TArray<FString>& ValueTexts,
	const TArray<FLinearColor>& Colors, const FString& Center, float Size)
{
	float Total = 0.f;
	for (const float V : Values)
	{
		Total += FMath::Max(0.f, V);
	}
	TSharedRef<SVerticalBox> Legend = SNew(SVerticalBox);
	for (int32 I = 0; I < Labels.Num(); ++I)
	{
		const float Share = Total > 0.f && Values.IsValidIndex(I) ? FMath::Max(0.f, Values[I]) / Total : 0.f;
		const FLinearColor Col = Colors.IsValidIndex(I) ? Colors[I] : GPStyle::TypeColor(I);
		Legend->AddSlot().AutoHeight().Padding(FMargin(0.f, 2.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)[SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::Pill)).BorderBackgroundColor(Col)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				SNew(STextBlock).Text(FText::FromString(Labels[I])).Font(GPStyle::Font(10)).ColorAndOpacity(GPStyle::Text)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%.0f%%"), Share * 100.f) + (ValueTexts.IsValidIndex(I) ? TEXT("  ") + ValueTexts[I] : FString())))
				.Font(GPStyle::Font(10)).ColorAndOpacity(GPStyle::Muted)
			]
		];
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 14.f, 0.f))
		[
			SNew(SGrandPlanPie).Values(Values).Colors(Colors).Center(Center).Size(Size)
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Legend];
}
