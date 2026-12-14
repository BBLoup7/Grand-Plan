// The look of Grand Plan: one dark palette, rounded cards, flat buttons and a few fonts.
// Every screen draws with these, so changing the look happens here.
#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"

namespace GPStyle
{
	// Palette
	extern const FLinearColor Bg;        // window background
	extern const FLinearColor Sidebar;   // navigation column
	extern const FLinearColor Surface;   // cards
	extern const FLinearColor Surface2;  // raised areas inside cards, table headers
	extern const FLinearColor Border;
	extern const FLinearColor Text;
	extern const FLinearColor Muted;
	extern const FLinearColor Faint;
	extern const FLinearColor Accent;
	extern const FLinearColor Good;
	extern const FLinearColor Bad;
	extern const FLinearColor Warn;

	enum class EButton : uint8
	{
		Primary,   // the main action of a card
		Secondary, // everyday actions
		Ghost,     // low-emphasis actions and table actions
		Nav,       // sidebar item
		NavActive, // selected sidebar item
		Chip,      // filter chips
		ChipActive
	};

	enum class EBrush : uint8
	{
		White,       // tint with a colour
		Card,        // rounded card with an outline
		Raised,      // rounded, lighter than a card
		Bar,         // top bar
		SidebarFill,
		RowOdd,      // table zebra rows
		HeaderRow,
		Pill,        // small rounded badge, tint with a colour
		Toast        // message card in the side panel
	};

	const FSlateBrush* Brush(EBrush Which);
	const FButtonStyle& Button(EButton Which);
	const FEditableTextBoxStyle& Input();
	FSlateFontInfo Font(int32 Size, bool bBold = false);
	FSlateFontInfo ChartFont(int32 Size, bool bBold = false); // exact size, for labels painted inside charts and maps
	FSlateFontInfo LightFont(int32 Size);

	/** A distinct colour per business type, for maps, legends and charts. */
	FLinearColor TypeColor(int32 Type);
}
