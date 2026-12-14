// Small custom-painted widgets: a bar chart for daily results and the city map.
#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateColorBrush.h"
#include "Widgets/SLeafWidget.h"

/** Bars for a series of values (negative values hang below the axis). */
class SGrandPlanBarChart : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanBarChart) : _Height(140.f) {}
		SLATE_ARGUMENT(TArray<float>, Values)
		SLATE_ARGUMENT(TArray<FString>, Labels)
		SLATE_ARGUMENT(FString, Title)
		SLATE_ARGUMENT(float, Height)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	TArray<float> Values;
	TArray<FString> Labels;
	FString Title;
	float Height = 140.f;
	FSlateColorBrush Brush = FSlateColorBrush(FLinearColor::White);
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
	FSlateColorBrush Brush = FSlateColorBrush(FLinearColor::White);
	float Columns = 1.f;
	float Rows = 1.f;
};
