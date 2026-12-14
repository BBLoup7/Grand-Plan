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

/** One marker on the city map. */
struct FGrandPlanMapMarker
{
	float X = 0.f;      // district grid position plus a small offset
	float Y = 0.f;
	FLinearColor Color = FLinearColor::White;
	bool bHighlight = false;
};

struct FGrandPlanMapDistrict
{
	float X = 0.f;
	float Y = 0.f;
	FString Name;
	FString Note;
	float Density = 0.f; // 0..1, residents and jobs
	float Rent = 1.f;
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
