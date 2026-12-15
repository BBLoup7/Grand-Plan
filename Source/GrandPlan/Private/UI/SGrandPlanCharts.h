// Custom-painted widgets: bar and line charts, a progress meter and the city map.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

/** Bars for a series of values (negative values hang below the axis). */
class SGrandPlanBarChart : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanBarChart) : _Height(150.f), _Color(FLinearColor(0.36f, 0.55f, 1.f)) {}
		SLATE_ARGUMENT(TArray<float>, Values)
		SLATE_ARGUMENT(TArray<FString>, Labels)
		SLATE_ARGUMENT(FString, Title)
		SLATE_ARGUMENT(FString, ValuePrefix)
		SLATE_ARGUMENT(float, Height)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	TArray<float> Values;
	TArray<FString> Labels;
	FString Title;
	FString ValuePrefix;
	float Height = 150.f;
	FLinearColor Color;
};

/** One line in a line chart. */
struct FGrandPlanSeries
{
	FString Name;
	TArray<float> Values;
	FLinearColor Color = FLinearColor::White;
};

/** Lines over time; every series shares the x axis but gets its own scale when bNormalize is set. */
class SGrandPlanLineChart : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanLineChart) : _Height(170.f), _bNormalize(false) {}
		SLATE_ARGUMENT(TArray<FGrandPlanSeries>, Series)
		SLATE_ARGUMENT(TArray<FString>, Labels)
		SLATE_ARGUMENT(FString, Title)
		SLATE_ARGUMENT(FString, Suffix)
		SLATE_ARGUMENT(float, Height)
		SLATE_ARGUMENT(bool, bNormalize)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	TArray<FGrandPlanSeries> Series;
	TArray<FString> Labels;
	FString Title;
	FString Suffix;
	float Height = 170.f;
	bool bNormalize = false;
};

/** A thin horizontal meter, 0..1. */
class SGrandPlanMeter : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanMeter) : _Width(120.f), _Color(FLinearColor(0.36f, 0.55f, 1.f)) {}
		SLATE_ATTRIBUTE(float, Fraction)
		SLATE_ARGUMENT(float, Width)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	TAttribute<float> Fraction;
	float Width = 120.f;
	FLinearColor Color;
};

/** One district on the city map and the city plan (declared first: both widgets take a list of them). */
struct FGrandPlanMapDistrict
{
	float X = 0.f;
	float Y = 0.f;
	FString Name;
	FString Note;
	float Density = 0.f; // 0..1, residents and jobs
	float Rent = 1.f;
};

/** One lot on the city plan. */
struct FGrandPlanLot
{
	int32 Id = 0;
	int32 GX = 0;
	int32 GY = 0;
	int32 Zone = 0;          // 0 residential, 1 commercial, 2 mixed-use, 3 industrial, 4 park
	float Density = 0.f;     // residential: 0..1 households
	TArray<FLinearColor> Units; // one colour per unit: tenant's type, or grey when vacant
	TArray<bool> UnitBuilding;  // true while a unit is under construction
	bool bMine = false;      // you own the lot
	bool bMyBusiness = false;// one of your businesses is here
	bool bForSale = false;
	bool bSelected = false;
	bool bDim = false;       // "find a place" mode: nothing here fits
	bool bMatch = false;     // "find a place" mode: an empty unit here fits
};

/** The city plan: lots coloured by zoning, units by tenant, roads between blocks. Click a lot to pick it. */
class SGrandPlanLotMap : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanLotMap) : _Cell(18.f), _Columns(28), _Rows(21), _BlockSide(7) {}
		SLATE_ARGUMENT(TArray<FGrandPlanLot>, Lots)
		SLATE_ARGUMENT(TArray<FGrandPlanMapDistrict>, Districts) // X, Y in district blocks
		SLATE_ARGUMENT(float, Cell)
		SLATE_ARGUMENT(int32, Columns)
		SLATE_ARGUMENT(int32, Rows)
		SLATE_ARGUMENT(int32, BlockSide)
		SLATE_ARGUMENT(TFunction<void(int32)>, OnPick)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	float PosOf(int32 Grid) const;   // pixel position of a lot index, roads included
	TArray<FGrandPlanLot> Lots;
	TArray<FGrandPlanMapDistrict> Districts;
	TMap<int32, int32> ByCell;        // gy * Columns + gx -> index into Lots
	float Cell = 18.f;
	int32 Columns = 28;
	int32 Rows = 21;
	int32 BlockSide = 7;
	TFunction<void(int32)> OnPick;
};

/** One marker on the city map. */
struct FGrandPlanMapMarker
{
	float X = 0.f;      // district grid position plus a small offset
	float Y = 0.f;
	FLinearColor Color = FLinearColor::White;
	bool bHighlight = false;
};

/** The flat planning map: districts as tiles shaded by density, businesses as dots. */
class SGrandPlanCityMap : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanCityMap) {}
		SLATE_ARGUMENT(TArray<FGrandPlanMapDistrict>, Districts)
		SLATE_ARGUMENT(TArray<FGrandPlanMapMarker>, Markers)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	TArray<FGrandPlanMapDistrict> Districts;
	TArray<FGrandPlanMapMarker> Markers;
	float Columns = 1.f;
	float Rows = 1.f;
};

/** A tiny line of recent values with a zero line, for headline numbers. */
class SGrandPlanSparkline : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanSparkline) : _Width(90.f), _Height(22.f) {}
		SLATE_ATTRIBUTE(TArray<float>, Values)
		SLATE_ARGUMENT(float, Width)
		SLATE_ARGUMENT(float, Height)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	TAttribute<TArray<float>> Values;
	float Width = 90.f;
	float Height = 22.f;
};

/** A friendly cartoon portrait, the same for the same seed: skin, hair, eyes, glasses, beard, clothes. */
class SGrandPlanFace : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanFace) : _Seed(0), _Size(48.f), _Mood(0.6f) {}
		SLATE_ARGUMENT(int32, Seed)
		SLATE_ARGUMENT(float, Size)
		SLATE_ARGUMENT(float, Mood)   // 0 frown .. 1 big smile
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	int32 Seed = 0;
	float Size = 48.f;
	float Mood = 0.6f;
};

/** A small picture of a product or service, picked from its name (scissors, cup, loaf, wrench...). */
class SGrandPlanProductIcon : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanProductIcon) : _Size(28.f), _Color(FLinearColor::White) {}
		SLATE_ARGUMENT(FString, Name)
		SLATE_ARGUMENT(float, Size)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	FString Name;
	float Size = 28.f;
	FLinearColor Color;
};

/** A pie drawn as a thick ring of slices, with an optional label in the middle. */
class SGrandPlanPie : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanPie) : _Size(120.f) {}
		SLATE_ARGUMENT(TArray<float>, Values)
		SLATE_ARGUMENT(TArray<FLinearColor>, Colors)
		SLATE_ARGUMENT(FString, Center)
		SLATE_ARGUMENT(float, Size)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	TArray<float> Values;
	TArray<FLinearColor> Colors;
	FString Center;
	float Size = 120.f;
};

/** A ring gauge with a value in the middle (morale, coverage, share...). */
class SGrandPlanDonut : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanDonut) : _Size(64.f), _Color(FLinearColor(0.36f, 0.55f, 1.f)) {}
		SLATE_ATTRIBUTE(float, Fraction)
		SLATE_ARGUMENT(FString, Center)
		SLATE_ARGUMENT(float, Size)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	TAttribute<float> Fraction;
	FString Center;
	float Size = 64.f;
	FLinearColor Color;
};

/** A drawn icon for a business type: a tinted tile with a simple line glyph. */
class SGrandPlanTypeIcon : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanTypeIcon) : _Size(28.f), _Color(FLinearColor::White) {}
		SLATE_ARGUMENT(FString, TypeId)
		SLATE_ARGUMENT(float, Size)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	FString TypeId;
	float Size = 28.f;
	FLinearColor Color;
};

/** A grid of cells shaded by value: rows (e.g. weekdays) by columns (e.g. hours). */
class SGrandPlanHeatmap : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanHeatmap) : _Rows(7), _Columns(24), _Color(FLinearColor(0.36f, 0.55f, 1.f)) {}
		SLATE_ARGUMENT(TArray<float>, Values) // Rows * Columns, row-major
		SLATE_ARGUMENT(TArray<FString>, RowLabels)
		SLATE_ARGUMENT(TArray<FString>, ColumnLabels)
		SLATE_ARGUMENT(FString, Title)
		SLATE_ARGUMENT(int32, Rows)
		SLATE_ARGUMENT(int32, Columns)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	TArray<float> Values;
	TArray<FString> RowLabels;
	TArray<FString> ColumnLabels;
	FString Title;
	int32 Rows = 7;
	int32 Columns = 24;
	FLinearColor Color;
};

/** What the player knows about a 0..1 trait: a shaded range, narrowing as they learn more. */
class SGrandPlanRangeBar : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanRangeBar) : _Lo(0.f), _Hi(1.f), _Width(160.f), _Color(FLinearColor(0.36f, 0.55f, 1.f)) {}
		SLATE_ARGUMENT(float, Lo)
		SLATE_ARGUMENT(float, Hi)
		SLATE_ARGUMENT(float, Width)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	float Lo = 0.f;
	float Hi = 1.f;
	float Width = 160.f;
	FLinearColor Color;
};

/** A pie with its legend beside it: label, share and a value text for each slice. */
TSharedRef<SWidget> GPPieWithLegend(const TArray<FString>& Labels, const TArray<float>& Values, const TArray<FString>& ValueTexts,
	const TArray<FLinearColor>& Colors, const FString& Center, float Size = 120.f);
