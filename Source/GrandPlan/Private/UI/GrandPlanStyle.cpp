#include "UI/GrandPlanStyle.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Misc/Paths.h"
#include "Fonts/CompositeFont.h"

namespace GPStyle
{
	const FLinearColor Bg = FLinearColor::FromSRGBColor(FColor(13, 15, 20));
	const FLinearColor Sidebar = FLinearColor::FromSRGBColor(FColor(17, 20, 27));
	const FLinearColor Surface = FLinearColor::FromSRGBColor(FColor(24, 28, 37));
	const FLinearColor Surface2 = FLinearColor::FromSRGBColor(FColor(32, 37, 48));
	const FLinearColor Border = FLinearColor::FromSRGBColor(FColor(44, 50, 64));
	const FLinearColor Text = FLinearColor::FromSRGBColor(FColor(231, 234, 240));
	const FLinearColor Muted = FLinearColor::FromSRGBColor(FColor(150, 160, 178));
	const FLinearColor Faint = FLinearColor::FromSRGBColor(FColor(98, 107, 125));
	const FLinearColor Accent = FLinearColor::FromSRGBColor(FColor(92, 141, 255));
	const FLinearColor Good = FLinearColor::FromSRGBColor(FColor(63, 190, 140));
	const FLinearColor Bad = FLinearColor::FromSRGBColor(FColor(236, 92, 96));
	const FLinearColor Warn = FLinearColor::FromSRGBColor(FColor(245, 176, 65));

	namespace
	{
		FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float T)
		{
			return FLinearColor::LerpUsingHSV(A, B, T);
		}

		FButtonStyle MakeButton(const FLinearColor& Normal, const FLinearColor& Hovered, const FLinearColor& Pressed, float Radius,
			const FLinearColor& Outline, const FMargin& Padding)
		{
			FButtonStyle Style = FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
			Style.SetNormal(FSlateRoundedBoxBrush(Normal, Radius, Outline, Outline.A > 0.f ? 1.f : 0.f));
			Style.SetHovered(FSlateRoundedBoxBrush(Hovered, Radius, Outline, Outline.A > 0.f ? 1.f : 0.f));
			Style.SetPressed(FSlateRoundedBoxBrush(Pressed, Radius, Outline, Outline.A > 0.f ? 1.f : 0.f));
			Style.SetDisabled(FSlateRoundedBoxBrush(Normal * FLinearColor(1.f, 1.f, 1.f, 0.35f), Radius));
			Style.SetNormalPadding(Padding);
			Style.SetPressedPadding(Padding);
			return Style;
		}
	}

	const FSlateBrush* Brush(EBrush Which)
	{
		static const FSlateColorBrush White(FLinearColor::White);
		static const FSlateRoundedBoxBrush Card(Surface, 10.f, Border, 1.f);
		static const FSlateRoundedBoxBrush Raised(Surface2, 8.f);
		static const FSlateColorBrush BarFill(Sidebar);
		static const FSlateColorBrush SidebarFill(Sidebar);
		static const FSlateColorBrush RowOdd(FLinearColor(1.f, 1.f, 1.f, 0.025f));
		static const FSlateRoundedBoxBrush HeaderRow(Surface2, 4.f);
		static const FSlateRoundedBoxBrush Pill(FLinearColor::White, 9.f);
		static const FSlateRoundedBoxBrush Toast(Surface2, 10.f, Border, 1.f);
		switch (Which)
		{
		case EBrush::White: return &White;
		case EBrush::Card: return &Card;
		case EBrush::Raised: return &Raised;
		case EBrush::Bar: return &BarFill;
		case EBrush::SidebarFill: return &SidebarFill;
		case EBrush::RowOdd: return &RowOdd;
		case EBrush::HeaderRow: return &HeaderRow;
		case EBrush::Pill: return &Pill;
		case EBrush::Toast: return &Toast;
		}
		return &White;
	}

	const FButtonStyle& Button(EButton Which)
	{
		const FLinearColor None(0.f, 0.f, 0.f, 0.f);
		static const FButtonStyle Primary = MakeButton(Accent, Mix(Accent, FLinearColor::White, 0.15f), Mix(Accent, FLinearColor::Black, 0.2f), 7.f, None, FMargin(16.f, 8.f));
		static const FButtonStyle Secondary = MakeButton(Surface2, Mix(Surface2, FLinearColor::White, 0.08f), Surface, 7.f, Border, FMargin(14.f, 7.f));
		static const FButtonStyle Ghost = MakeButton(None, FLinearColor(1.f, 1.f, 1.f, 0.06f), FLinearColor(1.f, 1.f, 1.f, 0.1f), 6.f, None, FMargin(8.f, 4.f));
		static const FButtonStyle Nav = MakeButton(None, FLinearColor(1.f, 1.f, 1.f, 0.05f), FLinearColor(1.f, 1.f, 1.f, 0.08f), 7.f, None, FMargin(12.f, 9.f));
		static const FButtonStyle NavActive = MakeButton(Accent * FLinearColor(1.f, 1.f, 1.f, 0.18f), Accent * FLinearColor(1.f, 1.f, 1.f, 0.24f),
			Accent * FLinearColor(1.f, 1.f, 1.f, 0.3f), 7.f, None, FMargin(12.f, 8.f));
		static const FButtonStyle Chip = MakeButton(Surface2, Mix(Surface2, FLinearColor::White, 0.08f), Surface, 13.f, Border, FMargin(10.f, 4.f));
		static const FButtonStyle ChipActive = MakeButton(Accent * FLinearColor(1.f, 1.f, 1.f, 0.25f), Accent * FLinearColor(1.f, 1.f, 1.f, 0.32f),
			Accent * FLinearColor(1.f, 1.f, 1.f, 0.4f), 13.f, Accent, FMargin(10.f, 4.f));
		switch (Which)
		{
		case EButton::Primary: return Primary;
		case EButton::Secondary: return Secondary;
		case EButton::Ghost: return Ghost;
		case EButton::Nav: return Nav;
		case EButton::NavActive: return NavActive;
		case EButton::Chip: return Chip;
		case EButton::ChipActive: return ChipActive;
		}
		return Secondary;
	}

	const FEditableTextBoxStyle& Input()
	{
		static const FEditableTextBoxStyle Style = []()
		{
			FEditableTextBoxStyle S = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
			S.SetBackgroundImageNormal(FSlateRoundedBoxBrush(Bg, 6.f, Border, 1.f));
			S.SetBackgroundImageHovered(FSlateRoundedBoxBrush(Bg, 6.f, Faint, 1.f));
			S.SetBackgroundImageFocused(FSlateRoundedBoxBrush(Bg, 6.f, Accent, 1.f));
			S.SetBackgroundImageReadOnly(FSlateRoundedBoxBrush(Surface, 6.f, Border, 1.f));
			S.SetForegroundColor(FSlateColor(Text));
			S.SetPadding(FMargin(8.f, 5.f));
			return S;
		}();
		return Style;
	}

	namespace
	{
		// The game's own type: Space Grotesk for titles, numbers and anything bold; Manrope for reading text.
		// Both are SIL Open Font License fonts shipped in Content/Fonts. Falls back to the engine font if missing.
		FSlateFontInfo GameFont(int32 Size, bool bBold)
		{
			static const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Fonts"));
			static const FString BoldPath = Dir / TEXT("SpaceGrotesk-Bold.ttf");
			static const FString RegularPath = Dir / TEXT("Manrope-Regular.ttf");
			// One composite font per file, built once and kept for the whole session.
			auto Load = [](const FString& Path) -> TSharedPtr<const FCompositeFont>
			{
				if (!FPaths::FileExists(Path))
				{
					return nullptr;
				}
				return MakeShared<FStandaloneCompositeFont>(NAME_None, Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			};
			static const TSharedPtr<const FCompositeFont> BoldFont = Load(BoldPath);
			static const TSharedPtr<const FCompositeFont> RegularFont = Load(RegularPath);
			if (bBold && BoldFont.IsValid())
			{
				return FSlateFontInfo(BoldFont, static_cast<float>(Size));
			}
			if (!bBold && RegularFont.IsValid())
			{
				return FSlateFontInfo(RegularFont, static_cast<float>(Size));
			}
			return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
		}
	}

	FSlateFontInfo Font(int32 Size, bool bBold)
	{
		// Small print is hard on the eyes: nothing under 10 points.
		return GameFont(FMath::Max(Size, 10), bBold);
	}

	FSlateFontInfo ChartFont(int32 Size, bool bBold)
	{
		return GameFont(Size, bBold);
	}

	FSlateFontInfo LightFont(int32 Size)
	{
		return FCoreStyle::GetDefaultFontStyle("Light", Size);
	}

	FLinearColor TypeColor(int32 Type)
	{
		static const FColor Colors[] = {
			FColor(240, 120, 170), FColor(214, 160, 92), FColor(110, 200, 160), FColor(120, 150, 240), FColor(230, 110, 220),
			FColor(245, 200, 90), FColor(240, 110, 80), FColor(170, 120, 240), FColor(90, 200, 230), FColor(150, 210, 90),
			FColor(250, 150, 110), FColor(200, 200, 210), FColor(120, 170, 220), FColor(176, 60, 90), FColor(230, 170, 120), FColor(160, 160, 120),
			FColor(200, 110, 60), FColor(100, 190, 255), FColor(70, 160, 200), FColor(150, 90, 160), FColor(190, 140, 90), FColor(130, 220, 200), FColor(90, 170, 70),
			FColor(240, 180, 150), FColor(150, 150, 230),
			FColor(160, 110, 80), FColor(235, 190, 70), FColor(255, 170, 200), FColor(120, 220, 140), FColor(110, 200, 210),
			FColor(200, 150, 230), FColor(140, 180, 255), FColor(220, 90, 90), FColor(180, 230, 90), FColor(170, 190, 200)};
		const int32 Count = static_cast<int32>(UE_ARRAY_COUNT(Colors));
		return FLinearColor::FromSRGBColor(Colors[((Type % Count) + Count) % Count]);
	}
}
