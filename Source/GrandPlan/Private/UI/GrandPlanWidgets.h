// Small building blocks shared by every screen: text, cards, buttons, KPI tiles, badges and
// zebra tables, all drawn in the Grand Plan style.
#pragma once

#include "CoreMinimal.h"
#include "UI/GrandPlanStyle.h"
#include "UI/SGrandPlanCharts.h"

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
		return SNew(STextBlock).Text(FText::FromString(Value)).Font(GPStyle::Font(Size)).ColorAndOpacity(Color).AutoWrapText(true).LineHeightPercentage(1.22f);
	}

	/** A small line-drawn icon on a tinted tile. Ids: business type ids, or ui_* glyphs (ui_coin, ui_chart, ui_people...). */
	inline TSharedRef<SWidget> Icon(const FString& Id, float Size = 22.f, const FLinearColor& Color = GPStyle::Accent)
	{
		return SNew(SGrandPlanTypeIcon).TypeId(Id).Size(Size).Color(Color);
	}

	/**
	 * Explanations stay out of the way: the first short sentence shows in faint type with an info
	 * icon, and the whole text appears when the mouse rests on it.
	 */
	inline TSharedRef<SWidget> HintPara(const FString& Value)
	{
		int32 Cut = INDEX_NONE;
		for (int32 I = 0; I + 1 < Value.Len(); ++I)
		{
			if ((Value[I] == TEXT('.') || Value[I] == TEXT(':') || Value[I] == TEXT('!') || Value[I] == TEXT('?')) && Value[I + 1] == TEXT(' '))
			{
				Cut = I + 1;
				break;
			}
		}
		FString First = Cut == INDEX_NONE ? Value : Value.Left(Cut);
		const bool bMore = First.Len() < Value.Len();
		if (First.Len() > 80)
		{
			First = TEXT("Details");
		}
		return SNew(SBorder)
			.BorderImage(GPStyle::Brush(GPStyle::EBrush::White))
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.f))
			.Padding(0.f)
			.ToolTipText(FText::FromString(Value))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
				[
					SNew(SGrandPlanTypeIcon).TypeId(TEXT("ui_info")).Size(16.f).Color(bMore ? GPStyle::Accent : GPStyle::Faint)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(First)).Font(GPStyle::Font(10)).ColorAndOpacity(GPStyle::Faint).AutoWrapText(true)
				]
			];
	}

	/** Picks a friendly icon for a caption such as "Personal cash" or "Profit, 30 days". */
	inline FString IconForCaption(const FString& Caption_)
	{
		const FString C = Caption_.ToLower();
		struct FPair { const TCHAR* Word; const TCHAR* Glyph; };
		static const FPair Pairs[] = {
			{TEXT("profit"), TEXT("ui_trend")}, {TEXT("margin"), TEXT("ui_trend")}, {TEXT("sales"), TEXT("ui_chart")}, {TEXT("revenue"), TEXT("ui_chart")},
			{TEXT("cash"), TEXT("ui_coin")}, {TEXT("money"), TEXT("ui_coin")}, {TEXT("worth"), TEXT("ui_coin")}, {TEXT("price"), TEXT("ui_coin")}, {TEXT("cost"), TEXT("ui_coin")},
			{TEXT("score"), TEXT("ui_star")}, {TEXT("credit"), TEXT("ui_card")}, {TEXT("loan"), TEXT("ui_bank")}, {TEXT("debt"), TEXT("ui_bank")}, {TEXT("rate"), TEXT("ui_bank")}, {TEXT("line"), TEXT("ui_card")},
			{TEXT("time"), TEXT("ui_clock")}, {TEXT("hour"), TEXT("ui_clock")}, {TEXT("day"), TEXT("ui_clock")}, {TEXT("break-even"), TEXT("ui_target")},
			{TEXT("staff"), TEXT("ui_people")}, {TEXT("employ"), TEXT("ui_people")}, {TEXT("customer"), TEXT("ui_people")}, {TEXT("people"), TEXT("ui_people")}, {TEXT("visit"), TEXT("ui_people")},
			{TEXT("morale"), TEXT("ui_heart")}, {TEXT("loyal"), TEXT("ui_heart")}, {TEXT("rating"), TEXT("ui_star")}, {TEXT("review"), TEXT("ui_star")}, {TEXT("reputation"), TEXT("ui_star")},
			{TEXT("quality"), TEXT("ui_star")}, {TEXT("stock"), TEXT("ui_box")}, {TEXT("order"), TEXT("ui_box")}, {TEXT("awareness"), TEXT("ui_megaphone")}, {TEXT("advert"), TEXT("ui_megaphone")}, {TEXT("campaign"), TEXT("ui_megaphone")},
			{TEXT("budget"), TEXT("ui_target")}, {TEXT("figures"), TEXT("ui_chart")}, {TEXT("statement"), TEXT("ui_list")}, {TEXT("ledger"), TEXT("ui_list")},
			{TEXT("forecast"), TEXT("ui_trend")}, {TEXT("balance"), TEXT("ui_bank")}, {TEXT("news"), TEXT("ui_news")}, {TEXT("calendar"), TEXT("ui_clock")}, {TEXT("map"), TEXT("ui_map")},
			{TEXT("confidence"), TEXT("ui_globe")}, {TEXT("economy"), TEXT("ui_globe")}, {TEXT("unemploy"), TEXT("ui_globe")}, {TEXT("business"), TEXT("ui_store")}, {TEXT("share"), TEXT("ui_target")},
		};
		for (const FPair& P : Pairs)
		{
			if (C.Contains(P.Word))
			{
				return P.Glyph;
			}
		}
		return FString();
	}

	inline TSharedRef<SWidget> Caption(const FString& Value)
	{
		return SNew(STextBlock).Text(FText::FromString(Value.ToUpper())).Font(GPStyle::Font(9, true)).ColorAndOpacity(GPStyle::Muted);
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
		// A little more air than the callers ask for: the screens read less cramped.
		Box->AddSlot().AutoHeight().Padding(FMargin(0.f, Gap * 0.75f))[Widget];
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
			// Every card title gets an icon: a matching one, or a plain bullet glyph.
			FString TitleGlyph = IconForCaption(Title);
			if (TitleGlyph.IsEmpty())
			{
				TitleGlyph = TEXT("ui_target");
			}
			Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))[Icon(TitleGlyph, 22.f, GPStyle::Accent)];
			Head->AddSlot().AutoWidth().VAlign(VAlign_Center)[TextLabel(Title, 14, true, FLinearColor::White)];
			if (!Hint.IsEmpty())
			{
				// The hint waits under an info icon until hovered.
				Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 0.f, 0.f))
				[
					SNew(SBorder)
					.BorderImage(GPStyle::Brush(GPStyle::EBrush::White))
					.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.f))
					.Padding(0.f)
					.ToolTipText(FText::FromString(Hint))
					[
						SNew(SGrandPlanTypeIcon).TypeId(TEXT("ui_info")).Size(18.f).Color(GPStyle::Faint)
					]
				];
			}
			Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))[Head];
		}
		Box->AddSlot().AutoHeight()[Content];
		return SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::Card)).Padding(FMargin(20.f, 18.f))[Box];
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
		TSharedRef<SHorizontalBox> Top = SNew(SHorizontalBox);
		Top->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Caption(Caption_)];
		FString Glyph = IconForCaption(Caption_);
		// A falling figure gets a falling arrow (a negative profit showed a rising one).
		if (Glyph == TEXT("ui_trend") && Value.TrimStart().StartsWith(TEXT("-")))
		{
			Glyph = TEXT("ui_trend_down");
		}
		else if (Glyph == TEXT("ui_trend") && !Value.Contains(TEXT("1")) && !Value.Contains(TEXT("2")) && !Value.Contains(TEXT("3")) && !Value.Contains(TEXT("4"))
			&& !Value.Contains(TEXT("5")) && !Value.Contains(TEXT("6")) && !Value.Contains(TEXT("7")) && !Value.Contains(TEXT("8")) && !Value.Contains(TEXT("9")))
		{
			Glyph = TEXT("ui_chart"); // exactly zero: no arrow either way
		}
		if (!Glyph.IsEmpty())
		{
			Top->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8.f, 0.f, 0.f, 0.f))[Icon(Glyph, 28.f, ValueColor == FLinearColor::White ? GPStyle::Accent : ValueColor)];
		}
		Box->AddSlot().AutoHeight()[Top];
		Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))[TextLabel(Value, 20, true, ValueColor)];
		if (!Note.IsEmpty())
		{
			Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))[SNew(STextBlock).Text(FText::FromString(Note)).Font(GPStyle::Font(10)).ColorAndOpacity(NoteColor).AutoWrapText(true)];
		}
		return SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::Card)).Padding(FMargin(18.f, 16.f))[SNew(SBox).MinDesiredWidth(160.f)[Box]];
	}

	/** A row of equally wide tiles. */
	inline TSharedRef<SWidget> TileRow(const TArray<TSharedRef<SWidget>>& Tiles)
	{
		TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
		for (int32 I = 0; I < Tiles.Num(); ++I)
		{
			Box->AddSlot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, I + 1 < Tiles.Num() ? 14.f : 0.f, 0.f))[Tiles[I]];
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
