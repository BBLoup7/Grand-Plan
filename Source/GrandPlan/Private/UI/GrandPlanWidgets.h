// Small building blocks shared by every screen: text, cards, buttons, KPI tiles, badges and
// zebra tables, all drawn in the Grand Plan style.
#pragma once

#include "CoreMinimal.h"
#include "UI/GrandPlanStyle.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "GrandPlanSim/Core.h"

#include <string>

namespace GPUI
{
	// ---- Formatting ----------------------------------------------------------------------

	inline FString S(const std::string& Value) { return FString(UTF8_TO_TCHAR(Value.c_str())); }
	inline std::string Std(const FString& Value) { return std::string(TCHAR_TO_UTF8(*Value)); }
	inline FString M(gp::Money Value) { return S(gp::formatMoney(Value)); }
	inline FString MS(gp::Money Value) { return S(gp::formatMoneyShort(Value)); }
	inline FString Pct(double Value) { return FString::Printf(TEXT("%.0f%%"), Value * 100.0); }
	inline FString Pct1(double Value) { return FString::Printf(TEXT("%.1f%%"), Value * 100.0); }
	inline FString SignedPct(double Value) { return FString::Printf(TEXT("%+.1f%%"), Value * 100.0); }
	inline FString Num(double Value) { return FText::AsNumber(static_cast<int64>(FMath::RoundToDouble(Value))).ToString(); }
	inline FString Dollars(double Value) { return FString::Printf(TEXT("%.2f"), Value); }
	inline FString HourText(int32 Hour) { return FString::Printf(TEXT("%02d:00"), Hour); }

	// ---- Text ------------------------------------------------------------------------------

	inline TSharedRef<SWidget> TextLabel(const FString& Value, int32 Size = 11, bool bBold = false, const FLinearColor& Color = GPStyle::Text)
	{
		return SNew(STextBlock).Text(FText::FromString(Value)).Font(GPStyle::Font(Size, bBold)).ColorAndOpacity(Color);
	}

	inline TSharedRef<SWidget> Para(const FString& Value, const FLinearColor& Color = GPStyle::Text, int32 Size = 11)
	{
		return SNew(STextBlock).Text(FText::FromString(Value)).Font(GPStyle::Font(Size)).ColorAndOpacity(Color).AutoWrapText(true);
	}

	inline TSharedRef<SWidget> Caption(const FString& Value)
	{
		return SNew(STextBlock).Text(FText::FromString(Value.ToUpper())).Font(GPStyle::Font(8, true)).ColorAndOpacity(GPStyle::Faint);
	}

	/** Page title with an optional one-line subtitle. */
	inline TSharedRef<SWidget> PageHeader(const FString& Title, const FString& Subtitle = FString())
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Title)).Font(GPStyle::Font(20, true)).ColorAndOpacity(FLinearColor::White)];
		if (!Subtitle.IsEmpty())
		{
			Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))[Para(Subtitle, GPStyle::Muted, 11)];
		}
		return Box;
	}

	// ---- Layout ----------------------------------------------------------------------------

	inline TSharedRef<SVerticalBox> Column() { return SNew(SVerticalBox); }
	inline TSharedRef<SHorizontalBox> HBox() { return SNew(SHorizontalBox); }

	inline void Add(const TSharedRef<SVerticalBox>& Box, const TSharedRef<SWidget>& Widget, float Gap = 6.f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.f, Gap * 0.5f))[Widget];
	}

	inline void AddRow(const TSharedRef<SHorizontalBox>& Box, const TSharedRef<SWidget>& Widget, float Gap = 8.f)
	{
		Box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, Gap, 0.f))[Widget];
	}

	inline void AddFill(const TSharedRef<SHorizontalBox>& Box, const TSharedRef<SWidget>& Widget, float Gap = 10.f)
	{
		Box->AddSlot().FillWidth(1.f).VAlign(VAlign_Top).Padding(FMargin(0.f, 0.f, Gap, 0.f))[Widget];
	}

	inline TSharedRef<SWidget> Spacer() { return SNew(SSpacer); }

	/** A rounded card. With a title, the title sits in a header line above the content. */
	inline TSharedRef<SWidget> Card(const TSharedRef<SWidget>& Content, const FString& Title = FString(), const FString& Hint = FString())
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		if (!Title.IsEmpty())
		{
			TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox);
			Head->AddSlot().AutoWidth().VAlign(VAlign_Center)[TextLabel(Title, 13, true, FLinearColor::White)];
			if (!Hint.IsEmpty())
			{
				Head->AddSlot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(FMargin(12.f, 0.f, 0.f, 0.f))[TextLabel(Hint, 10, false, GPStyle::Faint)];
			}
			Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[Head];
		}
		Box->AddSlot().AutoHeight()[Content];
		return SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::Card)).Padding(FMargin(16.f, 14.f))[Box];
	}

	/** A small coloured badge, for statuses like "For sale" or "Open". */
	inline TSharedRef<SWidget> Pill(const FString& Value, const FLinearColor& Color)
	{
		return SNew(SBorder)
			.BorderImage(GPStyle::Brush(GPStyle::EBrush::Pill))
			.BorderBackgroundColor(Color * FLinearColor(1.f, 1.f, 1.f, 0.18f))
			.Padding(FMargin(8.f, 2.f))
			[
				TextLabel(Value, 9, true, Color)
			];
	}

	/** A KPI tile: caption, big value and a coloured note under it. */
	inline TSharedRef<SWidget> Tile(const FString& Caption_, const FString& Value, const FString& Note = FString(), const FLinearColor& NoteColor = GPStyle::Muted,
		const FLinearColor& ValueColor = FLinearColor::White)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight()[Caption(Caption_)];
		Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))[TextLabel(Value, 18, true, ValueColor)];
		if (!Note.IsEmpty())
		{
			Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))[TextLabel(Note, 10, false, NoteColor)];
		}
		return SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::Card)).Padding(FMargin(14.f, 12.f))[SNew(SBox).MinDesiredWidth(150.f)[Box]];
	}

	/** A row of equally wide tiles. */
	inline TSharedRef<SWidget> TileRow(const TArray<TSharedRef<SWidget>>& Tiles)
	{
		TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
		for (int32 I = 0; I < Tiles.Num(); ++I)
		{
			Box->AddSlot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, I + 1 < Tiles.Num() ? 10.f : 0.f, 0.f))[Tiles[I]];
		}
		return Box;
	}

	inline TSharedRef<SWidget> Btn(const FString& Text_, TFunction<void()> OnClick, GPStyle::EButton Kind = GPStyle::EButton::Secondary, bool bEnabled = true)
	{
		const bool bPrimary = Kind == GPStyle::EButton::Primary;
		return SNew(SButton)
			.ButtonStyle(&GPStyle::Button(Kind))
			.IsEnabled(bEnabled)
			.OnClicked_Lambda([OnClick]()
			{
				OnClick();
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(FText::FromString(Text_))
				.Font(GPStyle::Font(10, bPrimary))
				.ColorAndOpacity(bPrimary ? FLinearColor::White : GPStyle::Text)
			];
	}

	// ---- Tables ----------------------------------------------------------------------------

	/** Header cell: row 0 of a table. */
	inline void HeaderCell(const TSharedRef<SGridPanel>& Grid, int32 Col, const FString& Text_)
	{
		Grid->AddSlot(Col, 0)
		[
			SNew(SBorder)
			.BorderImage(GPStyle::Brush(GPStyle::EBrush::White))
			.BorderBackgroundColor(GPStyle::Surface2)
			.Padding(FMargin(10.f, 7.f))
			[
				Caption(Text_)
			]
		];
	}

	inline void HeaderRow(const TSharedRef<SGridPanel>& Grid, const TArray<FString>& Names)
	{
		for (int32 C = 0; C < Names.Num(); ++C)
		{
			HeaderCell(Grid, C, Names[C]);
		}
	}

	/** Body cell with zebra striping by row. */
	inline void Cell(const TSharedRef<SGridPanel>& Grid, int32 Col, int32 RowIndex, const TSharedRef<SWidget>& Widget)
	{
		Grid->AddSlot(Col, RowIndex)
		[
			SNew(SBorder)
			.BorderImage(GPStyle::Brush(RowIndex % 2 == 0 ? GPStyle::EBrush::RowOdd : GPStyle::EBrush::White))
			.BorderBackgroundColor(RowIndex % 2 == 0 ? FLinearColor::White : FLinearColor(0.f, 0.f, 0.f, 0.f))
			.Padding(FMargin(10.f, 6.f))
			.VAlign(VAlign_Center)
			[
				Widget
			]
		];
	}
}
