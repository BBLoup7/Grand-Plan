#include "UI/SGrandPlanRoot.h"

#include "GrandPlanSimSubsystem.h"
#include "UI/GrandPlanStyle.h"
#include "UI/GrandPlanWidgets.h"
#include "UI/SGrandPlanCharts.h"

#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"

#include <algorithm>
#include <string>

using namespace GPUI;

namespace GPRoot
{
	// Colour names used throughout the screens (references, so they never copy before the palette exists).
	const FLinearColor& ColText = GPStyle::Text;
	const FLinearColor& ColDim = GPStyle::Muted;
	const FLinearColor& ColAccent = GPStyle::Accent;
	const FLinearColor& ColGood = GPStyle::Good;
	const FLinearColor& ColBad = GPStyle::Bad;
	const FLinearColor& ColWarn = GPStyle::Warn;

	FString ShiftText(const gp::Shift& Shift)
	{
		return Shift.works() ? FString::Printf(TEXT("%d-%d"), Shift.start, Shift.end) : FString(TEXT("-"));
	}

	bool ParseShift(const FString& Value, int32& Start, int32& End)
	{
		FString Trimmed = Value.TrimStartAndEnd();
		if (Trimmed.IsEmpty() || Trimmed == TEXT("-") || Trimmed.Equals(TEXT("off"), ESearchCase::IgnoreCase))
		{
			Start = 0;
			End = 0;
			return true;
		}
		FString Left, Right;
		if (!Trimmed.Split(TEXT("-"), &Left, &Right))
		{
			return false;
		}
		Start = FCString::Atoi(*Left);
		End = FCString::Atoi(*Right);
		return Start >= 0 && End <= 24 && End > Start;
	}
}

using namespace GPRoot;

// ---------------------------------------------------------------------------------------
// Construction and layout
// ---------------------------------------------------------------------------------------

namespace GPRoot
{
	struct FNavItem
	{
		EGrandPlanScreen Screen;
		const TCHAR* Name;
	};

	struct FNavSection
	{
		const TCHAR* Title;
		TArray<FNavItem> Items;
	};

	TArray<FNavSection> NavSections(bool bDev)
	{
		TArray<FNavSection> Sections = {
			{TEXT("Today"), {{EGrandPlanScreen::Briefing, TEXT("Morning briefing")}, {EGrandPlanScreen::Inbox, TEXT("Inbox")}, {EGrandPlanScreen::News, TEXT("News feed")}}},
			{TEXT("My businesses"), {{EGrandPlanScreen::Business, TEXT("Overview")}, {EGrandPlanScreen::Products, TEXT("Products and stock")},
				{EGrandPlanScreen::Staff, TEXT("Staff")}, {EGrandPlanScreen::Finance, TEXT("Finance")}, {EGrandPlanScreen::Marketing, TEXT("Marketing")},
				{EGrandPlanScreen::Growth, TEXT("Growth and tools")}, {EGrandPlanScreen::Deals, TEXT("Deals")}}},
			{TEXT("The city"), {{EGrandPlanScreen::Market, TEXT("Industries")}, {EGrandPlanScreen::Directory, TEXT("Business directory")},
				{EGrandPlanScreen::Economy, TEXT("Economy")}, {EGrandPlanScreen::City, TEXT("City map")}}},
			{TEXT("You"), {{EGrandPlanScreen::Banking, TEXT("Banking and money")}}},
		};
		if (bDev)
		{
			Sections.Add({TEXT("Development"), {{EGrandPlanScreen::Dev, TEXT("Dev controls")}}});
		}
		return Sections;
	}

	// One glyph per screen, for the menu and the page headings.
	const TCHAR* ScreenGlyph(EGrandPlanScreen Which)
	{
		switch (Which)
		{
		case EGrandPlanScreen::Briefing: return TEXT("ui_sun");
		case EGrandPlanScreen::Inbox: return TEXT("ui_mail");
		case EGrandPlanScreen::News: return TEXT("ui_news");
		case EGrandPlanScreen::Business: return TEXT("ui_store");
		case EGrandPlanScreen::Products: return TEXT("ui_box");
		case EGrandPlanScreen::Staff: return TEXT("ui_people");
		case EGrandPlanScreen::Finance: return TEXT("ui_chart");
		case EGrandPlanScreen::Marketing: return TEXT("ui_megaphone");
		case EGrandPlanScreen::Growth: return TEXT("ui_trend");
		case EGrandPlanScreen::Deals: return TEXT("ui_coin");
		case EGrandPlanScreen::Market: return TEXT("ui_factory");
		case EGrandPlanScreen::Directory: return TEXT("ui_list");
		case EGrandPlanScreen::Economy: return TEXT("ui_globe");
		case EGrandPlanScreen::City: return TEXT("ui_map");
		case EGrandPlanScreen::Banking: return TEXT("ui_bank");
		case EGrandPlanScreen::Dev: return TEXT("ui_gear");
		}
		return TEXT("ui_store");
	}

	const TCHAR* ScreenTitle(EGrandPlanScreen Which)
	{
		for (const FNavSection& Section : NavSections(true))
		{
			for (const FNavItem& Item : Section.Items)
			{
				if (Item.Screen == Which)
				{
					return Item.Name;
				}
			}
		}
		return TEXT("");
	}
}

void SGrandPlanRoot::Construct(const FArguments& InArgs)
{
	SimSubsystem = InArgs._Sim;
	if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get())
	{
		WorldChangedHandle = Sub->OnWorldChanged.AddLambda([this]() { bNeedsRebuild = true; });
	}

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
		SNew(SBorder)
		.BorderImage(GPStyle::Brush(GPStyle::EBrush::White))
		.BorderBackgroundColor(GPStyle::Bg)
		.Padding(0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SAssignNew(MenuArea, SBox).WidthOverride(248.f) // room for the scrollbar once a business is listed below
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[BuildTopBar()]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(22.f, 18.f, 14.f, 0.f))
					[
						SAssignNew(ContentArea, SBox)
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 18.f, 18.f, 0.f))
					[
						SAssignNew(SideArea, SBox).WidthOverride(320.f)
					]
				]
			]
		]
		]
		+ SOverlay::Slot()
		[
			SAssignNew(PopupArea, SBox)
		]
		+ SOverlay::Slot()
		[
			SAssignNew(MainMenuArea, SBox).Visibility_Lambda([this]() { return bMainMenu ? EVisibility::Visible : EVisibility::Collapsed; })
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 36.f))
		[
			SNew(SBorder)
			.Visibility_Lambda([this]() { return FPlatformTime::Seconds() < ToastUntil ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			.BorderImage(GPStyle::Brush(GPStyle::EBrush::White))
			.BorderBackgroundColor_Lambda([this]() { return bToastFailed ? FLinearColor(0.42f, 0.08f, 0.08f, 0.96f) : FLinearColor(0.06f, 0.30f, 0.16f, 0.96f); })
			.Padding(FMargin(18.f, 12.f))
			[
				SNew(SBox).MaxDesiredWidth(640.f)
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return FText::FromString((bToastFailed ? FString(TEXT("Not done: ")) : FString(TEXT("Done: "))) + ToastText); })
					.Font(GPStyle::Font(12, true))
					.ColorAndOpacity(FLinearColor::White)
					.AutoWrapText(true)
				]
			]
		]
	];
	Rebuild();
}

SGrandPlanRoot::~SGrandPlanRoot()
{
	if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get())
	{
		Sub->OnWorldChanged.Remove(WorldChangedHandle);
	}
}

void SGrandPlanRoot::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (bNeedsRebuild)
	{
		bNeedsRebuild = false;
		Rebuild();
	}
}

gp::World* SGrandPlanRoot::Sim() const
{
	UGrandPlanSimSubsystem* Sub = SimSubsystem.Get();
	return (Sub && Sub->IsReady()) ? &Sub->GetSim() : nullptr;
}

gp::Business* SGrandPlanRoot::Selected() const
{
	gp::World* W = Sim();
	if (!W)
	{
		return nullptr;
	}
	gp::Business* B = W->findBusiness(SelectedBusiness);
	return (B && B->playerOwned) ? B : nullptr;
}

void SGrandPlanRoot::Run(const gp::CommandResult& Result)
{
	if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get())
	{
		Sub->ReportCommand(Result);
		// A sound for what just happened: hiring, buying, selling, opening, or a refusal.
		const FString Msg = S(Result.message);
		FString Sound = TEXT("click");
		if (!Result.ok) Sound = TEXT("error");
		else if (Msg.Contains(TEXT(" joins ")) || Msg.Contains(TEXT("starts tomorrow")) || Msg.Contains(TEXT("signs the new contract"))) Sound = TEXT("hire");
		else if (Msg.Contains(TEXT("Sold")) || Msg.Contains(TEXT(" sold ")) || Msg.Contains(TEXT("Investors bought"))) Sound = TEXT("sale");
		else if (Msg.Contains(TEXT("lease")) || Msg.Contains(TEXT("is planned"))) Sound = TEXT("open");
		else if (Msg.Contains(TEXT("Bought")) || Msg.Contains(TEXT("bought")) || Msg.Contains(TEXT("Ordered")) || Msg.Contains(TEXT("order")) || Msg.Contains(TEXT("for $"))) Sound = TEXT("cash");
		Sub->PlaySfx(Sound);
	}
	if (!Result.message.empty())
	{
		ToastText = S(Result.message);
		bToastFailed = !Result.ok;
		ToastUntil = FPlatformTime::Seconds() + 4.5;
	}
	bNeedsRebuild = true;
}

void SGrandPlanRoot::Go(EGrandPlanScreen NewScreen)
{
	Screen = NewScreen;
	bNeedsRebuild = true;
}

void SGrandPlanRoot::Rebuild()
{
	if (gp::World* W = Sim())
	{
		// Keep a valid selection: default to the first business the player owns.
		if (SelectedBusiness != -2 && !Selected())
		{
			const std::vector<gp::Id> Owned = W->playerBusinesses();
			SelectedBusiness = Owned.empty() ? gp::kNoId : Owned.front();
		}
	}
	if (MenuArea.IsValid())
	{
		MenuArea->SetContent(BuildMenu());
	}
	if (MainMenuArea.IsValid())
	{
		MainMenuArea->SetContent(bMainMenu ? BuildMainMenu() : SNullWidget::NullWidget);
	}
	if (ContentArea.IsValid())
	{
		// Keep the scroll position when the same screen rebuilds after a click.
		const float Offset = (MainScroll.IsValid() && Screen == ScrolledScreen) ? MainScroll->GetScrollOffset() : 0.f;
		ScrolledScreen = Screen;
		ContentArea->SetContent(
			SAssignNew(MainScroll, SScrollBox)
			.ScrollBarAlwaysVisible(true)
			+ SScrollBox::Slot().Padding(FMargin(0.f, 0.f, 8.f, 24.f))
			[
				BuildScreen()
			]);
		MainScroll->SetScrollOffset(Offset);
	}
	if (SideArea.IsValid())
	{
		SideArea->SetContent(SNew(SScrollBox) + SScrollBox::Slot()[BuildSidePanel()]);
	}
	if (PopupArea.IsValid())
	{
		gp::World* W = Sim();
		if (W && PersonFile != gp::kNoId && W->findEmployee(PersonFile))
		{
			// A dimmed backdrop with the person's file in a centred window.
			PopupArea->SetVisibility(EVisibility::Visible);
			PopupArea->SetContent(
				SNew(SBorder)
				.BorderImage(GPStyle::Brush(GPStyle::EBrush::White))
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.62f))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Fill)
				.Padding(FMargin(40.f, 36.f))
				[
					SNew(SBox)
					.MaxDesiredWidth(1280.f)
					[
						SNew(SBorder)
						.BorderImage(GPStyle::Brush(GPStyle::EBrush::Raised))
						.Padding(FMargin(24.f))
						[
							SNew(SScrollBox) + SScrollBox::Slot()[BuildPersonFile()]
						]
					]
				]);
		}
		else
		{
			PersonFile = gp::kNoId;
			PopupArea->SetVisibility(EVisibility::Collapsed);
			PopupArea->SetContent(SNullWidget::NullWidget);
		}
	}
}

TSharedRef<SWidget> SGrandPlanRoot::Text(const FString& Value, int32 Size, bool bBold, FLinearColor Color) const
{
	return TextLabel(Value, Size, bBold, Color);
}

TSharedRef<SWidget> SGrandPlanRoot::Heading(const FString& Value, const FString& Subtitle) const
{
	// The screen's icon beside its title, and a little room under it.
	return SNew(SBox).Padding(FMargin(0.f, 0.f, 0.f, 6.f))
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 14.f, 0.f))[Icon(ScreenGlyph(Screen), 40.f, GPStyle::Accent)]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[PageHeader(Value, Subtitle)]
	];
}

TSharedRef<SWidget> SGrandPlanRoot::Button(const FString& Label, TFunction<void()> OnClick, bool bEnabled) const
{
	return Btn(Label, MoveTemp(OnClick), GPStyle::EButton::Secondary, bEnabled);
}

TSharedRef<SWidget> SGrandPlanRoot::PrimaryButton(const FString& Label, TFunction<void()> OnClick, bool bEnabled) const
{
	return Btn(Label, MoveTemp(OnClick), GPStyle::EButton::Primary, bEnabled);
}

TSharedRef<SWidget> SGrandPlanRoot::Input(const FString& Key, const FString& Default, float Width)
{
	if (!Inputs.Contains(Key))
	{
		Inputs.Add(Key, Default);
	}
	return SNew(SBox)
		.WidthOverride(Width)
		[
			SNew(SEditableTextBox)
			.Style(&GPStyle::Input())
			.Text_Lambda([this, Key]() { return FText::FromString(Inputs.FindRef(Key)); })
			.OnTextChanged_Lambda([this, Key](const FText& NewText) { Inputs.Add(Key, NewText.ToString()); })
			.Font(GPStyle::Font(10))
		];
}

FString SGrandPlanRoot::InputValue(const FString& Key) const
{
	return Inputs.FindRef(Key);
}

double SGrandPlanRoot::InputNumber(const FString& Key) const
{
	FString Clean = Inputs.FindRef(Key).Replace(TEXT(","), TEXT("")).Replace(TEXT("$"), TEXT(""));
	return FCString::Atod(*Clean);
}

TSharedRef<SWidget> SGrandPlanRoot::Panel(TSharedRef<SWidget> Content, const FString& Title, const FString& Hint) const
{
	return Card(Content, Title, Hint);
}

namespace
{
	// One colour per news category, shared by the News screen and the side panel.
	FLinearColor NewsTone(const FString& Category)
	{
		if (Category == TEXT("Closures")) return GPStyle::Bad;
		if (Category == TEXT("Openings") || Category == TEXT("Milestone")) return GPStyle::Good;
		if (Category == TEXT("Rivals")) return GPStyle::Warn;
		if (Category == TEXT("Economy") || Category == TEXT("Market")) return FLinearColor::FromSRGBColor(FColor(170, 130, 255));
		return GPStyle::Accent;
	}
}

FString SGrandPlanRoot::TimeCost(const char* ActionId, bool bViaAssistant) const
{
	gp::World* W = Sim();
	if (!W)
	{
		return FString();
	}
	const int32 Minutes = W->actionMinutes(ActionId, bViaAssistant);
	if (Minutes <= 0)
	{
		return TEXT("(free)");
	}
	if (Minutes % 60 == 0)
	{
		return FString::Printf(TEXT("(%dh)"), Minutes / 60);
	}
	return Minutes > 60 ? FString::Printf(TEXT("(%dh %02dm)"), Minutes / 60, Minutes % 60) : FString::Printf(TEXT("(%d min)"), Minutes);
}

TSharedRef<SWidget> SGrandPlanRoot::BuildTopBar()
{
	// Each stat is a caption over a live value; the values update every frame.
	auto Stat = [](const FString& Caption_, TFunction<FString()> Getter, TFunction<FLinearColor()> ColorGetter) -> TSharedRef<SWidget>
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Caption(Caption_)]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text_Lambda([Getter]() { return FText::FromString(Getter()); })
				.Font(GPStyle::Font(13, true))
				.ColorAndOpacity_Lambda([ColorGetter]() { return FSlateColor(ColorGetter()); })
			];
	};
	auto Divider = []() -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(1.f).HeightOverride(30.f)
			[
				SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::White)).BorderBackgroundColor(GPStyle::Border)
			];
	};

	TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
	auto AddStat = [&Bar, &Divider](const TSharedRef<SWidget>& Widget, bool bDivider)
	{
		Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 18.f, 0.f))[Widget];
		if (bDivider)
		{
			Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 18.f, 0.f))[Divider()];
		}
	};

	AddStat(Stat(TEXT("Today"), [this]() { gp::World* W = Sim(); return W ? S(gp::formatDay(W->today())) : FString(TEXT("-")); },
		[]() { return FLinearColor::White; }), true);

	// Time left, with a meter that drains as the day's hours are spent.
	TSharedRef<SVerticalBox> TimeBox = SNew(SVerticalBox);
	TimeBox->AddSlot().AutoHeight()[Stat(TEXT("Your time today"), [this]()
	{
		gp::World* W = Sim();
		if (!W) return FString();
		const int32 Left = W->minutesLeft();
		return FString::Printf(TEXT("%dh %02dm left"), Left / 60, Left % 60);
	}, [this]()
	{
		gp::World* W = Sim();
		return (W && W->minutesLeft() < 120) ? GPStyle::Warn : GPStyle::Text;
	})];
	TimeBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 5.f, 0.f, 0.f))
	[
		SNew(SGrandPlanMeter).Width(130.f).Color(GPStyle::Accent).Fraction_Lambda([this]()
		{
			gp::World* W = Sim();
			return W ? static_cast<float>(W->minutesLeft()) / static_cast<float>(FMath::Max(1, W->data.economy.budgetMinutes)) : 0.f;
		})
	];
	AddStat(TimeBox, false);
	AddStat(Stat(TEXT("Midnight run in"), [this]()
	{
		UGrandPlanSimSubsystem* Sub = SimSubsystem.Get();
		if (!Sub) return FString();
		const FTimespan T = Sub->TimeUntilMidnight();
		return FString::Printf(TEXT("%dh %02dm"), static_cast<int32>(T.GetTotalHours()), T.GetMinutes());
	}, []() { return GPStyle::Muted; }), true);

	Bar->AddSlot().FillWidth(1.f)[SNew(SSpacer)];

	AddStat(Stat(TEXT("Prime rate"), [this]() { gp::World* W = Sim(); return W ? Pct1(W->macro.primeRate) : FString(); }, []() { return GPStyle::Text; }), false);
	AddStat(Stat(TEXT("Confidence"), [this]()
	{
		gp::World* W = Sim();
		return W ? FString::Printf(TEXT("%.1f"), W->macro.confidence) : FString();
	}, [this]()
	{
		gp::World* W = Sim();
		return (W && W->macro.confidence >= 100.0) ? GPStyle::Good : GPStyle::Warn;
	}), true);
	AddStat(Stat(TEXT("Personal cash"), [this]() { gp::World* W = Sim(); return W ? M(W->personalCash()) : FString(); },
		[this]() { gp::World* W = Sim(); return (W && W->personalCash() < 0) ? GPStyle::Bad : GPStyle::Good; }), false);
	AddStat(Stat(TEXT("Credit score"), [this]() { gp::World* W = Sim(); return W ? FString::FromInt(W->player.creditScore) : FString(); },
		[this]()
		{
			gp::World* W = Sim();
			if (!W) return GPStyle::Text;
			return W->player.creditScore >= 700 ? GPStyle::Good : (W->player.creditScore >= 620 ? GPStyle::Text : GPStyle::Bad);
		}), false);

	// The empire strip: the headline money numbers in small type, always in view.
	TSharedRef<SHorizontalBox> Strip = SNew(SHorizontalBox);
	auto Mini = [this, &Strip](const FString& Label, TFunction<gp::Money(const gp::EmpireSummary&)> Getter, bool bSigned)
	{
		Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))[TextLabel(Label, 9, false, GPStyle::Faint)];
		Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 22.f, 0.f))
		[
			SNew(STextBlock)
			.Font(GPStyle::Font(10, true))
			.Text_Lambda([this, Getter, bSigned]()
			{
				gp::World* W = Sim();
				if (!W) return FText::GetEmpty();
				const gp::Money V = Getter(W->empireSummary());
				return FText::FromString((bSigned && V > 0 ? TEXT("+") : TEXT("")) + M(V));
			})
			.ColorAndOpacity_Lambda([this, Getter, bSigned]()
			{
				gp::World* W = Sim();
				if (!W || !bSigned) return FSlateColor(GPStyle::Text);
				const gp::Money V = Getter(W->empireSummary());
				return FSlateColor(V > 0 ? GPStyle::Good : (V < 0 ? GPStyle::Bad : GPStyle::Muted));
			})
		];
	};
	Mini(TEXT("Net worth"), [](const gp::EmpireSummary& E) { return E.netWorth; }, true);
	Mini(TEXT("Business cash"), [](const gp::EmpireSummary& E) { return E.businessCash; }, false);
	Mini(TEXT("Debt"), [](const gp::EmpireSummary& E) { return E.debt; }, false);
	Mini(TEXT("Profit yesterday"), [](const gp::EmpireSummary& E) { return E.profitYesterday; }, true);
	Mini(TEXT("Profit, 30 days"), [](const gp::EmpireSummary& E) { return E.profit30; }, true);
	Strip->AddSlot().AutoWidth().VAlign(VAlign_Center)
	[
		SNew(SGrandPlanSparkline).Width(110.f).Height(20.f).Values_Lambda([this]()
		{
			TArray<float> Out;
			if (gp::World* W = Sim())
			{
				for (const gp::Money V : W->empireSummary().dailyProfit)
				{
					Out.Add(static_cast<float>(V) / 100.f);
				}
			}
			return Out;
		})
	];
	Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.f, 0.f, 0.f, 0.f))[TextLabel(TEXT("daily profit"), 9, false, GPStyle::Faint)];

	// Music: what is playing, skip, and on or off.
	Strip->AddSlot().FillWidth(1.f)[SNew(SSpacer)];
	Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
	[
		SNew(STextBlock)
		.Font(GPStyle::Font(10))
		.ColorAndOpacity(GPStyle::Faint)
		.Text_Lambda([this]()
		{
			UGrandPlanSimSubsystem* Sub = SimSubsystem.Get();
			if (!Sub || Sub->CurrentTrackName().IsEmpty()) return FText::GetEmpty();
			return FText::FromString(Sub->IsMusicOn() ? TEXT("Playing: ") + Sub->CurrentTrackName() : FString(TEXT("Music off")));
		})
	];
	Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 4.f, 0.f))
	[
		SNew(SButton)
		.ButtonStyle(&GPStyle::Button(GPStyle::EButton::Ghost))
		.OnClicked_Lambda([this]()
		{
			if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get()) Sub->NextTrack();
			return FReply::Handled();
		})
		[
			TextLabel(TEXT("Next"), 10, false, GPStyle::Muted)
		]
	];
	Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
	[
		SNew(SButton)
		.ButtonStyle(&GPStyle::Button(GPStyle::EButton::Ghost))
		.OnClicked_Lambda([this]()
		{
			if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get()) Sub->SetMusicOn(!Sub->IsMusicOn());
			return FReply::Handled();
		})
		[
			SNew(STextBlock)
			.Font(GPStyle::Font(10))
			.ColorAndOpacity(GPStyle::Muted)
			.Text_Lambda([this]()
			{
				UGrandPlanSimSubsystem* Sub = SimSubsystem.Get();
				return FText::FromString(Sub && Sub->IsMusicOn() ? TEXT("Mute") : TEXT("Music on"));
			})
		]
	];

	return SNew(SBorder)
		.BorderImage(GPStyle::Brush(GPStyle::EBrush::Bar))
		.Padding(FMargin(22.f, 12.f, 4.f, 8.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Bar]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 8.f, 0.f, 0.f))[Strip]
		];
}

TSharedRef<SWidget> SGrandPlanRoot::BuildMenu()
{
	TSharedRef<SVerticalBox> Box = Column();
	// Brand
	Box->AddSlot().AutoHeight().Padding(FMargin(20.f, 20.f, 16.f, 22.f))
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[TextLabel(TEXT("GRAND PLAN"), 16, true, FLinearColor::White)]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))[TextLabel(TEXT("City of Calder"), 9, false, GPStyle::Faint)]
	];

	UGrandPlanSimSubsystem* Sub = SimSubsystem.Get();
	gp::World* W = Sim();
	for (const FNavSection& Section : NavSections(Sub && Sub->DevControlsEnabled()))
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(20.f, 10.f, 16.f, 4.f))[Caption(Section.Title)];
		for (const FNavItem& Item : Section.Items)
		{
			const EGrandPlanScreen Target = Item.Screen;
			const bool bActive = Screen == Target;
			FString Name = Item.Name;
			int32 Badge = 0;
			if (W && Target == EGrandPlanScreen::Inbox)
			{
				Badge = W->unreadInbox();
			}
			TSharedRef<SHorizontalBox> Content = SNew(SHorizontalBox);
			Content->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
			[
				Icon(ScreenGlyph(Target), 22.f, bActive ? GPStyle::Accent : GPStyle::Muted)
			];
			Content->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				TextLabel(Name, 11, bActive, bActive ? FLinearColor::White : GPStyle::Muted)
			];
			if (Badge > 0)
			{
				Content->AddSlot().AutoWidth().VAlign(VAlign_Center)[Pill(FString::FromInt(Badge), GPStyle::Warn)];
			}
			Box->AddSlot().AutoHeight().Padding(FMargin(10.f, 1.f))
			[
				SNew(SButton)
				.ButtonStyle(&GPStyle::Button(bActive ? GPStyle::EButton::NavActive : GPStyle::EButton::Nav))
				.OnClicked_Lambda([this, Target]()
				{
					Go(Target);
					return FReply::Handled();
				})
				[
					Content
				]
			];
		}
	}

	// Owned businesses at the bottom, for quick switching.
	if (W && !W->playerBusinesses().empty())
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(20.f, 18.f, 16.f, 4.f))[Caption(TEXT("Your businesses"))];
		for (const gp::Id Bid : W->playerBusinesses())
		{
			const gp::Business& B = W->businesses[static_cast<size_t>(Bid)];
			const bool bSel = Bid == SelectedBusiness;
			TSharedRef<SHorizontalBox> Content = SNew(SHorizontalBox);
			Content->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				SNew(SBox).WidthOverride(8.f).HeightOverride(8.f)
				[
					SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::Pill)).BorderBackgroundColor(GPStyle::TypeColor(B.type))
				]
			];
			Content->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[TextLabel(S(B.name), 10, bSel, bSel ? FLinearColor::White : GPStyle::Muted)];
			{
				// A small state tag and a count of red items, so trouble shows from any screen.
				int32 Red = 0;
				for (const gp::World::Attention& A : W->attentionFor(B))
				{
					Red += A.level >= 2 ? 1 : 0;
				}
				const FString StateTag = B.state == gp::BizState::Open ? (Red > 0 ? FString::Printf(TEXT("%d!"), Red) : FString())
					: B.state == gp::BizState::Setup ? FString(TEXT("setup")) : B.state == gp::BizState::Planning ? FString(TEXT("plan")) : FString(TEXT("closed"));
				if (!StateTag.IsEmpty())
				{
					Content->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(4.f, 0.f, 0.f, 0.f))
					[
						Pill(StateTag, Red > 0 || B.state == gp::BizState::Bankrupt ? GPStyle::Bad : GPStyle::Warn)
					];
				}
			}
			Box->AddSlot().AutoHeight().Padding(FMargin(10.f, 1.f))
			[
				SNew(SButton)
				.ButtonStyle(&GPStyle::Button(GPStyle::EButton::Nav))
				.OnClicked_Lambda([this, Bid]()
				{
					SelectedBusiness = Bid;
					if (Screen != EGrandPlanScreen::Products && Screen != EGrandPlanScreen::Staff && Screen != EGrandPlanScreen::Finance &&
						Screen != EGrandPlanScreen::Marketing && Screen != EGrandPlanScreen::Growth && Screen != EGrandPlanScreen::Deals)
					{
						Screen = EGrandPlanScreen::Business;
					}
					bNeedsRebuild = true;
					return FReply::Handled();
				})
				[
					Content
				]
			];
		}
	}

	Box->AddSlot().AutoHeight().Padding(FMargin(10.f, 18.f, 10.f, 12.f))
	[
		Btn(TEXT("Main menu"), [this]() { bMainMenu = true; bConfirmNewCity = false; bNeedsRebuild = true; }, GPStyle::EButton::Ghost)
	];

	return SNew(SBorder)
		.BorderImage(GPStyle::Brush(GPStyle::EBrush::SidebarFill))
		.Padding(0.f)
		[
			SNew(SScrollBox) + SScrollBox::Slot()[Box]
		];
}

TSharedRef<SWidget> SGrandPlanRoot::BuildMainMenu()
{
	gp::World* W = Sim();
	UGrandPlanSimSubsystem* Sub = SimSubsystem.Get();
	TSharedRef<SVerticalBox> Col = Column();
	Add(Col, TextLabel(TEXT("GRAND PLAN"), 44, true, FLinearColor::White), 0.f);
	Add(Col, TextLabel(TEXT("Build a business empire in Calder, one real day at a time."), 13, false, GPStyle::Muted), 6.f);
	if (W)
	{
		gp::Money Cash = W->personalCash();
		for (const gp::Id Bid : W->playerBusinesses())
		{
			Cash += W->businesses[static_cast<size_t>(Bid)].ledger.cash();
		}
		const int32 Owned = static_cast<int32>(W->playerBusinesses().size());
		Add(Col, Panel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[TextLabel(FString::Printf(TEXT("Your city: %s"), *S(gp::formatDay(W->today()))), 12, true, FLinearColor::White)]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))[TextLabel(Owned == 0 ? FString(TEXT("No business yet."))
				: FString::Printf(TEXT("%d business%s, %s in cash"), Owned, Owned == 1 ? TEXT("") : TEXT("es"), *MS(Cash)), 11, false, GPStyle::Muted)]), 24.f);
		Add(Col, PrimaryButton(TEXT("Continue"), [this]() { bMainMenu = false; bNeedsRebuild = true; }), 14.f);
	}
	Add(Col, Btn(bConfirmNewCity ? TEXT("Click again: this replaces your city for good") : TEXT("New city"), [this]()
	{
		if (!bConfirmNewCity && Sim())
		{
			bConfirmNewCity = true;
			bNeedsRebuild = true;
			return;
		}
		bConfirmNewCity = false;
		SelectedBusiness = gp::kNoId;
		if (UGrandPlanSimSubsystem* S2 = SimSubsystem.Get()) S2->StartNewWorld();
		bMainMenu = false;
		Screen = EGrandPlanScreen::Briefing;
		bNeedsRebuild = true;
	}, bConfirmNewCity ? GPStyle::EButton::Primary : GPStyle::EButton::Secondary), 8.f);
	if (Sub)
	{
		Add(Col, Btn(Sub->IsMusicOn() ? TEXT("Music: on") : TEXT("Music: off"), [this]()
		{
			if (UGrandPlanSimSubsystem* S2 = SimSubsystem.Get()) S2->SetMusicOn(!S2->IsMusicOn());
			bNeedsRebuild = true;
		}, GPStyle::EButton::Ghost), 8.f);
	}
	if (Sub)
	{
		Add(Col, Btn(Sub->IsSfxOn() ? TEXT("Sounds: on") : TEXT("Sounds: off"), [this]()
		{
			if (UGrandPlanSimSubsystem* S2 = SimSubsystem.Get()) S2->SetSfxOn(!S2->IsSfxOn());
			bNeedsRebuild = true;
		}, GPStyle::EButton::Ghost), 8.f);
	}
	Add(Col, Btn(TEXT("Quit"), []() { FPlatformMisc::RequestExit(false); }, GPStyle::EButton::Ghost), 8.f);
	Add(Col, Para(TEXT("The city keeps living while you are away: every midnight the whole economy moves on."), GPStyle::Faint, 10), 28.f); // wraps: one line ran past the menu column
	return SNew(SBorder)
		.BorderImage(GPStyle::Brush(GPStyle::EBrush::White))
		.BorderBackgroundColor(GPStyle::Bg)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(460.f)[Col]
		];
}

TSharedRef<SWidget> SGrandPlanRoot::BuildSidePanel()
{
	UGrandPlanSimSubsystem* Sub = SimSubsystem.Get();
	gp::World* W = Sim();
	TSharedRef<SVerticalBox> Box = Column();
	if (Sub && !Sub->GetLastMessage().IsEmpty())
	{
		const FLinearColor Tone = Sub->LastCommandFailed() ? ColBad : ColGood;
		Add(Box, SNew(SBorder)
			.BorderImage(GPStyle::Brush(GPStyle::EBrush::Toast))
			.Padding(FMargin(14.f, 12.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 10.f, 0.f))
				[
					SNew(SBox).WidthOverride(3.f)
					[
						SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::White)).BorderBackgroundColor(Tone)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					Para(Sub->GetLastMessage(), GPStyle::Text, 10)
				]
			], 0.f);
	}
	if (!W)
	{
		return Box;
	}
	const int32 Free = W->assistantMinutesFree();
	TSharedRef<SVerticalBox> Assist = Column();
	Add(Assist, SNew(SCheckBox)
		.IsEnabled(Free > 0)
		.IsChecked_Lambda([this]() { return bUseAssistant ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bUseAssistant = State == ECheckBoxState::Checked; bNeedsRebuild = true; })
		[
			TextLabel(TEXT("Give tasks to my assistant"), 10, true, Free > 0 ? GPStyle::Text : GPStyle::Faint)
		], 0.f);
	Add(Assist, HintPara(Free > 0 ? FString::Printf(TEXT("5 minutes of your time per task. %dh %02dm of their day left."), Free / 60, Free % 60)
		: FString(TEXT("No assistant yet. Hire one on the Staff screen to turn hours of work into 5-minute requests."))), 4.f);
	Add(Box, Panel(Assist, TEXT("Assistant")), 10.f);

	TSharedRef<SVerticalBox> InboxBox = Column();
	int32 Shown = 0;
	for (auto It = W->inbox.rbegin(); It != W->inbox.rend() && Shown < 5; ++It)
	{
		if (It->resolved || It->options.empty())
		{
			continue;
		}
		Add(InboxBox, Para(S(It->title), ColText, 10), 2.f);
		Add(InboxBox, TextLabel(TEXT("Decide by ") + S(gp::formatDay(It->deadline)), 9, false, ColWarn), 2.f);
		++Shown;
	}
	if (Shown == 0)
	{
		Add(InboxBox, HintPara(TEXT("Nothing waiting for you.")));
	}
	Add(InboxBox, Btn(TEXT("Open inbox"), [this]() { Go(EGrandPlanScreen::Inbox); }, GPStyle::EButton::Ghost), 6.f);
	Add(Box, Panel(InboxBox, TEXT("Needs a decision")), 10.f);

	TSharedRef<SVerticalBox> NewsBox = Column();
	int32 NewsShown = 0;
	// The sidebar keeps it short: the last five press headlines, one or two lines each.
	for (auto It = W->news.rbegin(); It != W->news.rend() && NewsShown < 5; ++It)
	{
		if (It->social)
		{
			continue;
		}
		++NewsShown;
		FString Headline = S(It->headline.empty() ? It->text : It->headline);
		if (Headline.Len() > 90)
		{
			Headline = Headline.Left(87).TrimEnd() + TEXT("...");
		}
		TSharedRef<SVerticalBox> Item = Column();
		TSharedRef<SHorizontalBox> PillRow = HBox();
		AddRow(PillRow, Pill(S(It->category), NewsTone(S(It->category))), 0.f);
		Add(Item, PillRow, 0.f);
		Add(Item, Para(Headline, GPStyle::Text, 10), 2.f);
		Add(NewsBox, Item, 6.f);
	}
	Add(NewsBox, Btn(TEXT("All news"), [this]() { Go(EGrandPlanScreen::News); }, GPStyle::EButton::Ghost), 6.f);
	Add(Box, Panel(NewsBox, TEXT("Latest news")), 10.f);
	return Box;
}

TSharedRef<SWidget> SGrandPlanRoot::BuildScreen()
{
	UGrandPlanSimSubsystem* Sub = SimSubsystem.Get();
	if (!Sim())
	{
		return Panel(Para(Sub ? Sub->GetStartupError() : FString(TEXT("The simulation is not running.")), ColBad));
	}
	switch (Screen)
	{
	case EGrandPlanScreen::Briefing: return BuildBriefing();
	case EGrandPlanScreen::Business: return BuildBusiness();
	case EGrandPlanScreen::Products: return BuildProducts();
	case EGrandPlanScreen::Staff: return BuildStaff();
	case EGrandPlanScreen::Finance: return BuildFinance();
	case EGrandPlanScreen::Banking: return BuildBanking();
	case EGrandPlanScreen::Marketing: return BuildMarketing();
	case EGrandPlanScreen::Growth: return BuildGrowth();
	case EGrandPlanScreen::Deals: return BuildDeals();
	case EGrandPlanScreen::Market: return BuildMarket();
	case EGrandPlanScreen::Directory: return BuildDirectory();
	case EGrandPlanScreen::Economy: return BuildEconomy();
	case EGrandPlanScreen::City: return BuildCity();
	case EGrandPlanScreen::Inbox: return BuildInbox();
	case EGrandPlanScreen::News: return BuildNews();
	case EGrandPlanScreen::Dev: return BuildDev();
	}
	return BuildBriefing();
}

TSharedRef<SWidget> SGrandPlanRoot::BuildNoBusiness()
{
	TSharedRef<SVerticalBox> Box = Column();
	// A friendly row of shopfronts instead of a bare sentence.
	TSharedRef<SHorizontalBox> Row = HBox();
	const TCHAR* Ideas[] = {TEXT("cafe"), TEXT("salon"), TEXT("bakery"), TEXT("autorepair"), TEXT("bookstore"), TEXT("gym"), TEXT("florist")};
	int32 Ix = 0;
	for (const TCHAR* Idea : Ideas)
	{
		AddRow(Row, Icon(Idea, 44.f, GPStyle::TypeColor(Ix++ * 3)), 10.f);
	}
	Add(Box, Row, 8.f);
	Add(Box, Text(TEXT("Every empire starts with one shop."), 16, true, FLinearColor::White), 6.f);
	Add(Box, Para(TEXT("Pick an industry, a district and a space, then get financing. Your starter line covers most of a small first business."), GPStyle::Muted, 11));
	Add(Box, PrimaryButton(TEXT("Plan your first business"), [this]() { SelectedBusiness = -2; Go(EGrandPlanScreen::Business); }), 12.f);
	return Panel(Box, TEXT("Nothing here yet"));
}

TSharedRef<SWidget> SGrandPlanRoot::BuildBusinessPicker()
{
	gp::World* W = Sim();
	TSharedRef<SWrapBox> Chips = SNew(SWrapBox).UseAllottedSize(true);
	for (const gp::Id Id : W->playerBusinesses())
	{
		const gp::Business& B = W->businesses[static_cast<size_t>(Id)];
		const bool bSel = Id == SelectedBusiness;
		Chips->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))
		[
			SNew(SButton)
			.ButtonStyle(&GPStyle::Button(bSel ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip))
			.OnClicked_Lambda([this, Id]()
			{
				SelectedBusiness = Id;
				bNeedsRebuild = true;
				return FReply::Handled();
			})
			[
				TextLabel(S(B.name), 10, bSel, bSel ? FLinearColor::White : GPStyle::Muted)
			]
		];
	}
	return Chips;
}

// ---------------------------------------------------------------------------------------
// Briefing
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildBriefing()
{
	gp::World* W = Sim();
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Good morning"), S(gp::formatDay(W->today())) + TEXT(". Here is what happened overnight.")), 0.f);

	// Headline numbers across everything the player owns.
	gp::Money Sales = 0;
	gp::Money Profit = 0;
	gp::Money Cash = 0;
	double Customers = 0;
	int32 Open = 0;
	for (const gp::Id Id : W->playerBusinesses())
	{
		const gp::Business& B = W->businesses[static_cast<size_t>(Id)];
		Cash += B.ledger.cash();
		if (B.state == gp::BizState::Open)
		{
			++Open;
		}
		if (!B.history.empty() && B.history.back().day == W->today() - 1)
		{
			Sales += B.history.back().revenue;
			Profit += B.history.back().profit;
			Customers += B.history.back().served;
		}
	}
	TArray<TSharedRef<SWidget>> Tiles;
	Tiles.Add(Tile(TEXT("Yesterday's sales"), M(Sales), FString::Printf(TEXT("%.0f customers"), Customers)));
	Tiles.Add(Tile(TEXT("Yesterday's profit"), M(Profit), Profit > 0 ? FString(TEXT("in the black")) : (Profit < 0 ? FString(TEXT("a loss")) : FString(TEXT("no trading yet"))),
		Profit > 0 ? GPStyle::Good : (Profit < 0 ? GPStyle::Bad : GPStyle::Muted)));
	Tiles.Add(Tile(TEXT("Business cash"), M(Cash), FString::Printf(TEXT("%d open of %d"), Open, static_cast<int32>(W->playerBusinesses().size()))));
	Tiles.Add(Tile(TEXT("Economy"), FString::Printf(TEXT("%.1f"), W->macro.confidence), TEXT("consumer confidence"), GPStyle::Muted,
		W->macro.confidence >= 100.0 ? GPStyle::Good : GPStyle::Warn));
	Add(Box, TileRow(Tiles), 16.f);

	TSharedRef<SVerticalBox> Lines = Column();
	for (const std::string& Line : W->briefing)
	{
		Add(Lines, Para(S(Line)), 3.f);
	}
	if (W->playerBusinesses().empty())
	{
		Add(Lines, PrimaryButton(TEXT("Plan your first business"), [this]() { SelectedBusiness = -2; Go(EGrandPlanScreen::Business); }), 12.f);
	}
	Add(Box, Panel(Lines, TEXT("Overnight report")), 8.f);

	for (const gp::Id Id : W->playerBusinesses())
	{
		const gp::Business& B = W->businesses[static_cast<size_t>(Id)];
		if (B.history.empty())
		{
			continue;
		}
		const gp::DayStats& Last = B.history.back();
		TArray<float> Served;
		TArray<float> Lost;
		TArray<FString> Labels;
		for (int32 H = 0; H < gp::kHoursPerDay; ++H)
		{
			Served.Add(Last.servedByHour[static_cast<size_t>(H)]);
			Lost.Add(-Last.lostByHour[static_cast<size_t>(H)]);
			Labels.Add(FString::Printf(TEXT("%dh"), H));
		}
		TSharedRef<SHorizontalBox> Charts = HBox();
		AddFill(Charts, SNew(SGrandPlanBarChart).Values(Served).Labels(Labels).Title(TEXT("Customers served by hour")).Height(150.f).Color(GPStyle::TypeColor(B.type)));
		AddFill(Charts, SNew(SGrandPlanBarChart).Values(Lost).Labels(Labels).Title(TEXT("Turned away by queues")).Height(150.f), 0.f);
		Add(Box, Panel(Charts, S(B.name), TEXT("yesterday, hour by hour")), 8.f);
	}

	TSharedRef<SWrapBox> Achievements = SNew(SWrapBox).UseAllottedSize(true);
	for (const gp::Achievement& A : W->achievements)
	{
		const bool bDone = A.unlocked >= 0;
		Achievements->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))
		[
			Pill(S(A.name) + (bDone ? TEXT("  ") + S(gp::isoDay(A.unlocked)) : FString()), bDone ? GPStyle::Good : GPStyle::Faint)
		];
	}
	Add(Box, Panel(Achievements, TEXT("Achievements")), 8.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Business: planning, launch, hours, shifts, books, permits, suppliers
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildPlanFirstBusiness()
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	TSharedRef<SVerticalBox> Box = Column();
	TSharedRef<SHorizontalBox> Top = HBox();
	AddFill(Top, Heading(W->player.firstBusinessUsed ? TEXT("Plan a new business") : TEXT("Plan your first business"),
		W->player.firstBusinessUsed ? TEXT("Pick an industry, a district, a space and the quality of equipment.")
									: TEXT("Your first plan is free: it costs none of today's hours. Pick an industry, a district, a space and the equipment.")));
	if (!W->playerBusinesses().empty())
	{
		AddRow(Top, Button(TEXT("Back to my businesses"), [this]() { SelectedBusiness = gp::kNoId; bNeedsRebuild = true; }), 0.f);
	}
	Add(Box, Top, 0.f);
	PlanType = FMath::Clamp(PlanType, 0, static_cast<int32>(D.types.size()) - 1);

	// 1. Industry cards, with filters by risk tier and sector.
	const FString RiskPick = Inputs.FindRef(TEXT("plan_risk"));
	const FString SectorPick = Inputs.FindRef(TEXT("plan_sector"));
	TSharedRef<SVerticalBox> Filters = Column();
	{
		TSharedRef<SWrapBox> RiskRow = SNew(SWrapBox).UseAllottedSize(true);
		RiskRow->AddSlot().Padding(FMargin(0.f, 0.f, 8.f, 4.f)).VAlign(VAlign_Center)[Text(TEXT("Risk"), 10, true, ColDim)];
		const TCHAR* Tiers[] = {TEXT(""), TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D")};
		for (const TCHAR* Tier : Tiers)
		{
			const FString Val(Tier);
			RiskRow->AddSlot().Padding(FMargin(0.f, 0.f, 4.f, 4.f))[Btn(Val.IsEmpty() ? FString(TEXT("All")) : Val, [this, Val]() { Inputs.Add(TEXT("plan_risk"), Val); bNeedsRebuild = true; },
				RiskPick == Val ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)];
		}
		Add(Filters, RiskRow, 0.f);
		TSharedRef<SWrapBox> SecRow = SNew(SWrapBox).UseAllottedSize(true);
		SecRow->AddSlot().Padding(FMargin(0.f, 0.f, 8.f, 4.f)).VAlign(VAlign_Center)[Text(TEXT("Industry"), 10, true, ColDim)];
		TArray<FString> Sectors;
		Sectors.Add(FString());
		for (const gp::BusinessTypeDef& Td : D.types)
		{
			Sectors.AddUnique(S(Td.sector));
		}
		for (const FString& Sec : Sectors)
		{
			SecRow->AddSlot().Padding(FMargin(0.f, 0.f, 4.f, 4.f))[Btn(Sec.IsEmpty() ? FString(TEXT("All")) : Sec, [this, Sec]() { Inputs.Add(TEXT("plan_sector"), Sec); bNeedsRebuild = true; },
				SectorPick == Sec ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)];
		}
		Add(Filters, SecRow, 4.f);
	}
	TSharedRef<SWrapBox> Types = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 T = 0; T < static_cast<int32>(D.types.size()); ++T)
	{
		const gp::BusinessTypeDef& Def = D.types[static_cast<size_t>(T)];
		if ((!RiskPick.IsEmpty() && RiskPick[0] != static_cast<TCHAR>(Def.riskTier)) || (!SectorPick.IsEmpty() && SectorPick != S(Def.sector)))
		{
			continue;
		}
		const gp::IndustryStats Stats = W->industryStats(T);
		const bool bSel = T == PlanType;
		TSharedRef<SVerticalBox> Inner = Column();
		TSharedRef<SHorizontalBox> NameRow = HBox();
		NameRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
		[
			SNew(SBox).WidthOverride(10.f).HeightOverride(10.f)[SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::Pill)).BorderBackgroundColor(GPStyle::TypeColor(T))]
		];
		NameRow->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(S(Def.name))).Font(GPStyle::Font(11, true)).ColorAndOpacity(FLinearColor::White).AutoWrapText(true)]; // wraps: the wider game font cut long names
		NameRow->AddSlot().AutoWidth().VAlign(VAlign_Center)[Pill(FString::Printf(TEXT("%c"), Def.riskTier), /* just the letter: "Risk B" clipped long names */
			Def.riskTier <= 'B' ? GPStyle::Good : (Def.riskTier == 'C' ? GPStyle::Warn : GPStyle::Bad))];
		Add(Inner, NameRow, 0.f);
		Add(Inner, TextLabel(FString::Printf(TEXT("Typical sales %s/yr"), *MS(gp::toCents(Def.typicalRevenue))), 10, false, GPStyle::Muted), 6.f);
		Add(Inner, TextLabel(FString::Printf(TEXT("Startup about %s"), *MS(gp::toCents(Def.startupCost))), 10, false, GPStyle::Muted), 2.f);
		Add(Inner, TextLabel(FString::Printf(TEXT("%d rivals, %s a day each"), Stats.open, *MS(gp::toCents(Stats.avgDailyRevenue))), 10, false, GPStyle::Faint), 2.f);
		Types->AddSlot().Padding(FMargin(0.f, 0.f, 10.f, 10.f))
		[
			SNew(SBox).WidthOverride(240.f)
			[
				SNew(SButton)
				.ButtonStyle(&GPStyle::Button(bSel ? GPStyle::EButton::ChipActive : GPStyle::EButton::Secondary))
				.OnClicked_Lambda([this, T]()
				{
					PlanType = T;
					PlanSpace = gp::kNoId;
					bNeedsRebuild = true;
					return FReply::Handled();
				})
				[
					SNew(SBox).Padding(FMargin(4.f, 6.f))[Inner]
				]
			]
		];
	}
	Add(Filters, Types, 8.f);
	Add(Box, Panel(Filters, TEXT("1. Industry"), TEXT("the letter is the risk tier: how banks see it (A safest)")), 14.f);
	const gp::BusinessTypeDef& Type = D.types[static_cast<size_t>(PlanType)];

	// 2. District: cards with the character of each place, and how it looks for this industry.
	TSharedRef<SWrapBox> DCards = SNew(SWrapBox).UseAllottedSize(true);
	double MaxPeople = 1.0;
	for (const gp::DistrictDef& Dd : D.districts)
	{
		MaxPeople = FMath::Max(MaxPeople, Dd.residents + Dd.jobs);
	}
	for (int32 Di = 0; Di < static_cast<int32>(D.districts.size()); ++Di)
	{
		const gp::DistrictDef& Dist = D.districts[static_cast<size_t>(Di)];
		int32 Rivals = 0;
		for (const gp::Business& Bz : W->businesses)
		{
			Rivals += (Bz.type == PlanType && Bz.district == Di && Bz.state == gp::BizState::Open) ? 1 : 0;
		}
		int32 FreeSpaces = 0;
		int32 Ready = 0;
		for (const gp::Id Sid : W->vacantSpacesFor(PlanType))
		{
			if (W->spaces[static_cast<size_t>(Sid)].district != Di)
			{
				continue;
			}
			++FreeSpaces;
			Ready += W->spaces[static_cast<size_t>(Sid)].lastType == PlanType ? 1 : 0;
		}
		FString Feel = Dist.tourism > 0.15 ? TEXT("Tourists and nightlife") : (Dist.students > 0.25 ? TEXT("Students and cheap eats")
			: (Dist.jobs > Dist.residents * 1.2 ? TEXT("Office crowds at lunch") : (Dist.wealth > 0.5 ? TEXT("Well-off, quiet streets") : TEXT("Families and locals"))));
		const bool bSel = Di == PlanDistrict;
		const float People = static_cast<float>((Dist.residents + Dist.jobs) / MaxPeople);
		const float RivalBar = FMath::Clamp(static_cast<float>(Rivals) / 6.f, 0.f, 1.f);
		const float RentBar = FMath::Clamp(static_cast<float>((Dist.rentMult - 0.6) / 1.2), 0.f, 1.f);
		TSharedRef<SVerticalBox> Inner = Column();
		Add(Inner, TextLabel(S(Dist.name), 12, true, FLinearColor::White), 0.f);
		Add(Inner, TextLabel(Feel, 10, false, GPStyle::Accent), 2.f);
		auto BarRow = [](const TCHAR* Label, float Frac, FLinearColor Col) -> TSharedRef<SWidget>
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(64.f)[SNew(STextBlock).Text(FText::FromString(Label)).Font(GPStyle::Font(9)).ColorAndOpacity(GPStyle::Muted)]]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(SGrandPlanMeter).Width(120.f).Fraction(Frac).Color(Col)];
		};
		Add(Inner, BarRow(TEXT("People"), People, GPStyle::Good), 6.f);
		Add(Inner, BarRow(TEXT("Rivals"), RivalBar, GPStyle::Bad), 3.f);
		Add(Inner, BarRow(TEXT("Rent"), RentBar, GPStyle::Warn), 3.f);
		Add(Inner, TextLabel(FreeSpaces == 0 ? FString(TEXT("No free space"))
			: FString::Printf(TEXT("%d free space%s%s"), FreeSpaces, FreeSpaces == 1 ? TEXT("") : TEXT("s"), Ready > 0 ? *FString::Printf(TEXT(", %d ready-built"), Ready) : TEXT("")),
			10, false, FreeSpaces > 0 ? (Ready > 0 ? GPStyle::Good : GPStyle::Text) : GPStyle::Faint), 6.f);
		DCards->AddSlot().Padding(FMargin(0.f, 0.f, 10.f, 10.f))
		[
			SNew(SBox).WidthOverride(220.f)
			[
				SNew(SButton)
				.ButtonStyle(&GPStyle::Button(bSel ? GPStyle::EButton::ChipActive : GPStyle::EButton::Secondary))
				.IsEnabled(FreeSpaces > 0)
				.OnClicked_Lambda([this, Di]() { PlanDistrict = Di; PlanSpace = gp::kNoId; bNeedsRebuild = true; return FReply::Handled(); })
				[
					SNew(SBox).Padding(FMargin(4.f, 6.f))[Inner]
				]
			]
		];
	}
	Add(Box, Panel(DCards, TEXT("2. District"), TEXT("busy places bring customers, rivals and rent; each crowd buys differently")), 10.f);

	// 3. Space
	if (PlanDistrict >= 0)
	{
		TSharedRef<SGridPanel> SGrid = SNew(SGridPanel);
		HeaderRow(SGrid, {TEXT(""), TEXT("Size"), TEXT("Rent a month"), TEXT("Build-out"), TEXT("Landlord")});
		int32 SRow = 0;
		for (const gp::Id Sid : W->vacantSpacesFor(PlanType))
		{
			const gp::Space& Sp = W->spaces[static_cast<size_t>(Sid)];
			if (Sp.district != PlanDistrict)
			{
				continue;
			}
			++SRow;
			const gp::Money Monthly = gp::toCents((Sp.rentPerSqftYear + D.economy.camPerSqftYear) * Sp.sqft / 12.0);
			const int32 Fit = W->fitoutDays(PlanType, Sid);
			const bool bSel = Sid == PlanSpace;
			Cell(SGrid, 0, SRow, Btn(bSel ? TEXT("Selected") : TEXT("Choose"), [this, Sid]() { PlanSpace = Sid; bNeedsRebuild = true; },
				bSel ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip));
			Cell(SGrid, 1, SRow, Text(FString::Printf(TEXT("%.0f sq ft"), Sp.sqft)));
			Cell(SGrid, 2, SRow, Text(MS(Monthly)));
			Cell(SGrid, 3, SRow, Sp.lastType == PlanType ? Pill(FString::Printf(TEXT("Ready-built: %d days"), Fit), GPStyle::Good)
				: Text(FString::Printf(TEXT("Full fit-out: %d days"), Fit), 10, false, ColDim));
			Cell(SGrid, 4, SRow, Text(S(W->landlords[static_cast<size_t>(Sp.landlord)].name), 10, false, ColDim));
		}
		Add(Box, Panel(SGrid, TEXT("3. Space"), TEXT("rent is triple net plus common-area charges")), 10.f);
		if (PlanSpace != gp::kNoId)
		{
			Add(Box, Panel(BuildSpotReport(PlanType, PlanSpace, false), TEXT("What this spot could do"), TEXT("estimates, not promises: walk the block or buy a study to narrow them")), 10.f);
		}
	}

	// 4. Kit and cost
	if (PlanSpace != gp::kNoId)
	{
		TSharedRef<SVerticalBox> Kit = Column();
		TSharedRef<SHorizontalBox> Kits = HBox();
		for (const gp::KitTierDef& K : Type.kits)
		{
			const int32 Tier = K.tier;
			const bool bSel = Tier == PlanTier;
			TSharedRef<SVerticalBox> Inner = Column();
			Add(Inner, TextLabel(S(K.name), 12, true, FLinearColor::White), 0.f);
			Add(Inner, TextLabel(MS(gp::toCents(K.cost)), 16, true, bSel ? GPStyle::Accent : GPStyle::Text), 4.f);
			Add(Inner, TextLabel(FString::Printf(TEXT("Quality %.0f, %d stations"), K.quality * 100.0, K.points), 10, false, GPStyle::Muted), 2.f);
			AddFill(Kits, SNew(SButton)
				.ButtonStyle(&GPStyle::Button(bSel ? GPStyle::EButton::ChipActive : GPStyle::EButton::Secondary))
				.OnClicked_Lambda([this, Tier]()
				{
					PlanTier = Tier;
					bNeedsRebuild = true;
					return FReply::Handled();
				})
				[
					SNew(SBox).Padding(FMargin(6.f, 8.f))[Inner]
				]);
		}
		Add(Kit, Kits, 0.f);
		const gp::LaunchCost Cost = W->launchCost(PlanType, PlanSpace, PlanTier);
		TArray<TSharedRef<SWidget>> CostTiles;
		CostTiles.Add(Tile(TEXT("Cash to launch"), MS(Cost.total()), TEXT("plus working capital"), GPStyle::Muted, GPStyle::Warn));
		CostTiles.Add(Tile(TEXT("Kit"), MS(Cost.kit)));
		CostTiles.Add(Tile(TEXT("Deposit"), MS(Cost.deposit), TEXT("two months of rent")));
		CostTiles.Add(Tile(TEXT("Permits, stock, insurance"), MS(Cost.permits + Cost.firstStock + Cost.insurance)));
		Add(Kit, TileRow(CostTiles), 12.f);
		if (!Cost.kitNote.empty())
		{
			Add(Kit, Para(S(Cost.kitNote) + (Cost.usedKitCredit > 0 ? FString::Printf(TEXT(" You get %s back."), *MS(Cost.usedKitCredit)) : FString()), ColGood, 10), 8.f);
		}
		TSharedRef<SHorizontalBox> NameRow = HBox();
		AddRow(NameRow, Text(TEXT("Name"), 11, false, ColDim));
		AddRow(NameRow, Input(TEXT("plan_name"), TEXT("My ") + S(Type.name), 260.f));
		AddRow(NameRow, PrimaryButton(TEXT("Plan this business ") + TimeCost(W->player.firstBusinessUsed ? "start_business" : "start_first_business"), [this]()
		{
			gp::World* Wn = Sim();
			const gp::CommandResult R = Wn->startBusiness(PlanType, PlanSpace, PlanTier, Std(InputValue(TEXT("plan_name"))));
			if (R.ok)
			{
				SelectedBusiness = R.createdId;
				PlanSpace = gp::kNoId;
			}
			Run(R);
		}));
		Add(Kit, NameRow, 12.f);
		Add(Box, Panel(Kit, TEXT("4. Equipment and cost"), TEXT("the quick way; after planning you can choose every item yourself")), 10.f);
	}
	return Box;
}

TSharedRef<SWidget> SGrandPlanRoot::BuildBusiness()
{
	gp::World* W = Sim();
	if (SelectedBusiness == -2 || W->playerBusinesses().empty())
	{
		return BuildPlanFirstBusiness();
	}
	gp::Business* B = Selected();
	if (!B)
	{
		return BuildNoBusiness();
	}
	const gp::GameData& D = W->data;
	const gp::BusinessTypeDef& Type = D.types[static_cast<size_t>(B->type)];
	const gp::Id Id = B->id;
	TSharedRef<SVerticalBox> Box = Column();
	TSharedRef<SHorizontalBox> Header = HBox();
	AddFill(Header, BuildBusinessPicker());
	AddRow(Header, Button(TEXT("+ Plan another business"), [this]() { SelectedBusiness = -2; bNeedsRebuild = true; }), 0.f);
	Add(Box, Header, 0.f);

	{
		// What needs you, most urgent first.
		const std::vector<gp::World::Attention> Todo = W->attentionFor(*B);
		if (!Todo.empty())
		{
			TSharedRef<SVerticalBox> Need = Column();
			for (const gp::World::Attention& A : Todo)
			{
				const FLinearColor Col = A.level >= 2 ? ColBad : (A.level == 1 ? ColWarn : ColDim);
				TSharedRef<SHorizontalBox> Row = HBox();
				AddRow(Row, SNew(SBox).WidthOverride(8.f).HeightOverride(8.f)[SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::Pill)).BorderBackgroundColor(Col)], 8.f);
				AddFill(Row, Text(S(A.text), 11, A.level >= 2, A.level >= 2 ? FLinearColor::White : ColText));
				Add(Need, Row, 3.f);
			}
			Add(Box, Panel(Need, TEXT("Needs you"), TEXT("red stops trading, amber costs you soon")), 8.f);
		}
	}
	if (B->state == gp::BizState::Setup)
	{
		// Make the state impossible to miss: nothing runs until the doors open.
		const bool bPermits = W->permitValid(*B, B->readyDay);
		Add(Box, Panel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("SETTING UP: opens %s"), *S(gp::formatDay(FMath::Max(B->readyDay, W->today() + 1)))), 16, true, ColWarn)]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))[Text(bPermits
				? FString(TEXT("The kit is being installed. You can hire and plan shifts now; nobody works, sells or gets paid until opening day."))
				: FString(TEXT("Waiting on permits: it cannot open until every required permit is in.")), 11, false, ColText)]), 10.f);
	}

	TSharedRef<SHorizontalBox> Title = HBox();
	AddRow(Title, Heading(S(B->name), FString::Printf(TEXT("%s in %s"), *S(Type.name), *S(D.districts[static_cast<size_t>(B->district)].name))), 14.f);
	const FLinearColor StateColor = B->state == gp::BizState::Open ? GPStyle::Good : (B->state == gp::BizState::Bankrupt ? GPStyle::Bad : GPStyle::Warn);
	AddRow(Title, Pill(S(gp::bizStateName(B->state)), StateColor));
	Add(Box, Title, 8.f);

	gp::Money Sales30 = 0;
	gp::Money Profit30 = 0;
	const int32 N = static_cast<int32>(B->history.size());
	for (int32 I = FMath::Max(0, N - 30); I < N; ++I)
	{
		Sales30 += B->history[static_cast<size_t>(I)].revenue;
		Profit30 += B->history[static_cast<size_t>(I)].profit;
	}
	TArray<TSharedRef<SWidget>> Tiles;
	Tiles.Add(Tile(TEXT("Cash"), M(B->ledger.cash()), B->ledger.cash() < 0 ? FString(TEXT("overdrawn")) : FString(), GPStyle::Bad,
		B->ledger.cash() < 0 ? GPStyle::Bad : FLinearColor::White));
	Tiles.Add(Tile(TEXT("Sales, 30 days"), MS(Sales30)));
	Tiles.Add(Tile(TEXT("Profit, 30 days"), MS(Profit30), FString(), GPStyle::Muted, Profit30 >= 0 ? GPStyle::Good : GPStyle::Bad));
	Tiles.Add(Tile(TEXT("Quality / service"), FString::Printf(TEXT("%.0f / %.0f"), W->storeQuality(*B) * 100.0, B->service * 100.0), TEXT("out of 100")));
	Add(Box, TileRow(Tiles), 12.f);

	if (B->state == gp::BizState::Planning)
	{
		const gp::LaunchCost Cost = W->launchCost(B->type, B->space, B->kitTier, B);
		const bool bFunded = B->ledger.cash() >= Cost.total();
		TSharedRef<SVerticalBox> Plan = Column();
		Add(Plan, Para(FString::Printf(TEXT("Launching needs %s in the business account; it has %s. Banks decide small loans on the spot and larger ones at midnight. You can also invest your own money."),
			*MS(Cost.total()), *MS(B->ledger.cash()))));
		Add(Plan, HintPara(FString::Printf(TEXT("This space opens %d days after you sign the lease."), W->fitoutDays(B->type, B->space))), 4.f);
		TSharedRef<SHorizontalBox> Actions = HBox();
		AddRow(Actions, bFunded ? Button(TEXT("Banking"), [this]() { Go(EGrandPlanScreen::Banking); })
								: PrimaryButton(TEXT("Get financing"), [this]() { Go(EGrandPlanScreen::Banking); }));
		AddRow(Actions, bFunded ? PrimaryButton(TEXT("Sign the lease and order the kit ") + TimeCost("launch_business"), [this, Id]() { Run(Sim()->launchBusiness(Id)); })
								: Button(TEXT("Sign the lease and order the kit ") + TimeCost("launch_business"), [this, Id]() { Run(Sim()->launchBusiness(Id)); }, false));
		Add(Plan, Actions, 10.f);
		Add(Box, Panel(Plan, bFunded ? TEXT("Next step: sign the lease") : TEXT("Next step: financing")), 8.f);
		if (!Type.gear.empty())
		{
			// Every item is a choice; the quick kits set them all at once.
			TSharedRef<SVerticalBox> Gear = Column();
			TSharedRef<SHorizontalBox> Quick = HBox();
			AddRow(Quick, Text(TEXT("Quick:"), 11, true, ColDim), 8.f);
			for (const gp::KitTierDef& K : Type.kits)
			{
				const int32 Tier = K.tier;
				AddRow(Quick, Btn(FString::Printf(TEXT("All %s  %s"), *S(K.name), *MS(gp::toCents(K.cost))), [this, Id, Tier]() { Run(Sim()->setKitTier(Id, Tier)); }, GPStyle::EButton::Chip), 6.f);
			}
			Add(Gear, Quick, 0.f);
			for (int32 I = 0; I < static_cast<int32>(Type.gear.size()); ++I)
			{
				const gp::GearItemDef& G = Type.gear[static_cast<size_t>(I)];
				const int32 Cur = B->gear.empty() ? B->kitTier : B->gear[static_cast<size_t>(I)];
				TSharedRef<SHorizontalBox> Row = HBox();
				AddRow(Row, SNew(SBox).WidthOverride(170.f)[Text(S(G.name), 11, true, FLinearColor::White)], 6.f);
				AddRow(Row, SNew(SBox).WidthOverride(260.f)[Text(S(G.note), 10, false, ColDim)], 6.f);
				if (!G.station)
				{
					AddRow(Row, Btn(TEXT("Skip"), [this, Id, I]() { Run(Sim()->setGear(Id, I, 0)); }, Cur == 0 ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip), 4.f);
				}
				for (const gp::KitTierDef& K : Type.kits)
				{
					const int32 Tier = K.tier;
					const double Price = G.station ? G.share * K.cost / FMath::Max(1, K.points) : G.share * K.cost;
					static const TCHAR* Grades[] = {TEXT("Basic"), TEXT("Pro"), TEXT("Premium")};
					const TCHAR* Grade = Grades[FMath::Clamp(Tier - 1, 0, 2)];
					AddRow(Row, Btn(FString::Printf(TEXT("%s %s%s"), Grade, *MS(gp::toCents(Price)), G.station ? TEXT(" each") : TEXT("")),
						[this, Id, I, Tier]() { Run(Sim()->setGear(Id, I, Tier)); }, Cur == Tier ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip), 4.f);
				}
				if (G.station)
				{
					const int32 Count = W->kitPoints(*B);
					AddRow(Row, Btn(TEXT("-"), [this, Id, Count]() { Run(Sim()->setStations(Id, Count - 1)); }, GPStyle::EButton::Ghost), 2.f);
					AddRow(Row, Text(FString::Printf(TEXT("%d"), Count), 12, true, FLinearColor::White), 2.f);
					AddRow(Row, Btn(TEXT("+"), [this, Id, Count]() { Run(Sim()->setStations(Id, Count + 1)); }, GPStyle::EButton::Ghost), 0.f);
				}
				Add(Gear, Row, 6.f);
			}
			Add(Gear, HintPara(FString::Printf(TEXT("Equipment total %s. Each station needs someone on it to serve (use - and + for how many); skipped items drag the whole place down. Extra vehicles are bought on their own, under Equipment and vehicles."), *MS(Cost.kit))), 8.f);
			Add(Box, Panel(Gear, TEXT("Equipment, item by item"), TEXT("set before you sign; quality shows above")), 8.f);
		}
		return Box;
	}
	if (B->state == gp::BizState::Setup)
	{
		FString Pending;
		for (const gp::PermitState& P : B->permits)
		{
			if (P.pending)
			{
				Pending += FString::Printf(TEXT(" %s ready %s."), *S(D.permits[static_cast<size_t>(P.permit)].name), *S(gp::formatDay(P.readyDay)));
			}
		}
		Add(Box, Panel(Para(FString::Printf(TEXT("The kit is installed on %s.%s Hire staff now so someone is on shift when you open."),
			*S(gp::formatDay(B->readyDay)), *Pending), ColWarn), TEXT("Fit-out in progress")), 8.f);
	}

	// Yesterday
	if (!B->history.empty())
	{
		const gp::DayStats& Last = B->history.back();
		Add(Box, Panel(Para(FString::Printf(TEXT("Sales %s from %.0f customers. %.0f turned away by queues and %.0f found nobody on shift; %s lost to stockouts. Profit %s."),
			*M(Last.revenue), Last.served, FMath::Max(0.0, Last.lostCapacity - Last.lostUnstaffed), Last.lostUnstaffed, *M(Last.lostStockRevenue), *M(Last.profit))),
			TEXT("Yesterday"), S(gp::formatDay(Last.day))), 8.f);
	}

	// Memberships and deals in progress.
	{
		const gp::BusinessTypeDef& Ty = D.types[static_cast<size_t>(B->type)];
		double MemberVisits = 0;
		bool bMembership = false;
		for (size_t P = 0; P < Ty.products.size(); ++P)
		{
			bMembership = bMembership || Ty.products[P].billing == 1;
		}
		if (bMembership)
		{
			const int32 HistLen = static_cast<int32>(B->history.size());
			for (int32 Q = FMath::Max(0, HistLen - 30); Q < HistLen; ++Q)
			{
				MemberVisits += B->history[static_cast<size_t>(Q)].served;
			}
			Add(Box, Panel(Para(FString::Printf(TEXT("About %.0f customers on monthly plans (%.0f visits in 30 days). Plan fees of %s are earned so far this month and arrive on the 1st."),
				MemberVisits / gp::kVisitsPerMember, MemberVisits, *M(B->ledger.balance(gp::Account::Receivables)))), TEXT("Monthly plans")), 8.f);
		}
		if (!B->deals.empty())
		{
			gp::Money Pipeline = 0;
			gp::Day Next = 0;
			for (const gp::PendingDeal& Deal : B->deals)
			{
				Pipeline += Deal.amount;
				Next = Next == 0 ? Deal.closes : FMath::Min(Next, Deal.closes);
			}
			Add(Box, Panel(Para(FString::Printf(TEXT("%d deals in progress worth %s if they all close (most do, some fall through). Next closing date: %s."),
				static_cast<int32>(B->deals.size()), *MS(Pipeline), *S(gp::formatDay(Next)))), TEXT("Deal pipeline")), 8.f);
		}
	}

	// When the customers come: the last four weeks by weekday and hour.
	if (B->history.size() >= 7)
	{
		TArray<float> Served;
		TArray<float> Lost;
		Served.Init(0.f, 7 * 24);
		Lost.Init(0.f, 7 * 24);
		const int32 HistN = static_cast<int32>(B->history.size());
		for (int32 K = FMath::Max(0, HistN - 28); K < HistN; ++K)
		{
			const gp::DayStats& St = B->history[static_cast<size_t>(K)];
			const int32 Wd = gp::weekdayOf(St.day);
			for (int32 H = 0; H < 24; ++H)
			{
				Served[Wd * 24 + H] += St.servedByHour[static_cast<size_t>(H)];
				Lost[Wd * 24 + H] += St.lostByHour[static_cast<size_t>(H)];
			}
		}
		const TArray<FString> Days = {TEXT("Mon"), TEXT("Tue"), TEXT("Wed"), TEXT("Thu"), TEXT("Fri"), TEXT("Sat"), TEXT("Sun")};
		TArray<FString> Hours;
		for (int32 H = 0; H < 24; ++H)
		{
			Hours.Add(FString::Printf(TEXT("%02d"), H));
		}
		TSharedRef<SHorizontalBox> Maps = HBox();
		AddFill(Maps, SNew(SGrandPlanHeatmap).Title(TEXT("Customers served, last 4 weeks")).Values(Served).RowLabels(Days).ColumnLabels(Hours).Color(GPStyle::Good));
		AddFill(Maps, SNew(SGrandPlanHeatmap).Title(TEXT("Turned away by queues")).Values(Lost).RowLabels(Days).ColumnLabels(Hours).Color(GPStyle::Bad), 0.f);
		Add(Box, Maps, 10.f);
	}

	TSharedRef<SHorizontalBox> TwoCols = HBox();
	TSharedRef<SVerticalBox> LeftCol = Column();
	TSharedRef<SVerticalBox> RightCol = Column();

	// Opening hours
	{
		TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
		HeaderRow(Grid, {TEXT("Day"), TEXT("Opens"), TEXT("Closes"), TEXT("")});
		for (int32 Wd = 0; Wd < gp::kDaysPerWeek; ++Wd)
		{
			const FString OpenKey = FString::Printf(TEXT("open_%d_%d"), Id, Wd);
			const FString CloseKey = FString::Printf(TEXT("close_%d_%d"), Id, Wd);
			Cell(Grid, 0, Wd + 1, Text(S(gp::weekdayName(Wd))));
			Cell(Grid, 1, Wd + 1, Input(OpenKey, FString::FromInt(B->openHour[static_cast<size_t>(Wd)]), 50.f));
			Cell(Grid, 2, Wd + 1, Input(CloseKey, FString::FromInt(B->closeHour[static_cast<size_t>(Wd)]), 50.f));
			Cell(Grid, 3, Wd + 1, Btn(TEXT("Set"), [this, Id, Wd, OpenKey, CloseKey]()
			{
				Run(Sim()->setHours(Id, Wd, static_cast<int>(InputNumber(OpenKey)), static_cast<int>(InputNumber(CloseKey))));
				Inputs.Remove(OpenKey);
				Inputs.Remove(CloseKey);
			}, GPStyle::EButton::Ghost));
		}
		TSharedRef<SVerticalBox> HoursBox = Column();
		Add(HoursBox, Grid, 0.f);
		TSharedRef<SHorizontalBox> Presets = HBox();
		AddRow(Presets, Btn(TEXT("Open 24/7"), [this, Id]()
		{
			Run(Sim()->setHours(Id, -1, 0, 24));
			TArray<FString> Keys;
			Inputs.GetKeys(Keys);
			for (const FString& K : Keys)
			{
				if (K.StartsWith(TEXT("open_")) || K.StartsWith(TEXT("close_"))) Inputs.Remove(K);
			}
		}, GPStyle::EButton::Secondary));
		AddRow(Presets, TextLabel(TEXT("night hours (22-6) pay staff 15% more"), 10, false, GPStyle::Faint));
		Add(HoursBox, Presets, 8.f);
		Add(LeftCol, Panel(HoursBox, TEXT("Opening hours"), TimeCost("set_hours") + TEXT(" per change; open = close stays closed")), 0.f);

		// Open hours with no one scheduled.
		const std::vector<gp::ShiftGap> Gaps = W->shiftGaps(*B);
		if (!Gaps.empty() && !D.types[static_cast<size_t>(B->type)].selfServe && B->state == gp::BizState::Open)
		{
			FString GapText;
			for (const gp::ShiftGap& G : Gaps)
			{
				GapText += FString::Printf(TEXT("%s%s %02d:00-%02d:00"), GapText.IsEmpty() ? TEXT("") : TEXT(",  "), *S(gp::weekdayName(G.weekday)), G.from, G.to);
			}
			Add(LeftCol, Panel(Para(GapText + TEXT(". Customers who come then find nobody and leave, and some write reviews about it."), GPStyle::Warn, 10),
				TEXT("Nobody on shift"), TEXT("next 7 days")), 10.f);
		}
	}

	// Owner's shift
	if (B->state == gp::BizState::Open)
	{
		Add(RightCol, Panel(BuildShiftPlanner(*B), TEXT("Work a shift yourself"), TEXT("pick what you do and when; costs those hours of your day")), 0.f);
	}

	// Books
	{
		TSharedRef<SVerticalBox> Books = Column();
		TSharedRef<SHorizontalBox> Modes = HBox();
		const bool bQuick = !B->accountingService && !B->booksByHand;
		AddRow(Modes, Btn(TEXT("Quick ") + TimeCost("do_books"), [this, Id]()
		{
			if (Sim()->findBusiness(Id)->accountingService) { Run(Sim()->setAccountingService(Id, false)); }
			Run(Sim()->setBooksByHand(Id, false));
		}, bQuick ? GPStyle::EButton::Primary : GPStyle::EButton::Ghost, !bQuick));
		AddRow(Modes, Btn(TEXT("By hand"), [this, Id]() { Run(Sim()->setBooksByHand(Id, true)); },
			B->booksByHand ? GPStyle::EButton::Primary : GPStyle::EButton::Ghost, !B->booksByHand));
		AddRow(Modes, Btn(FString::Printf(TEXT("Accounting firm ~%s/wk"), *MS(W->accountingFirmFee(*B))), [this, Id]() { Run(Sim()->setAccountingService(Id, true)); },
			B->accountingService ? GPStyle::EButton::Primary : GPStyle::EButton::Ghost, !B->accountingService));
		Add(Books, Modes, 8.f);
		if (B->accountingService)
		{
			Add(Books, Para(FString::Printf(TEXT("An accounting firm sorts every line in detail: $%.2f a bank line plus %.1f%% of sales. This week about %s."),
				D.economy.accountingPerLine, D.economy.accountingRevenueShare * 100.0, *MS(W->accountingFirmFee(*B)))));
		}
		else
		{
			if (B->state != gp::BizState::Open)
			{
				Add(Books, Para(TEXT("Weekly books start the week you open."), ColDim));
			}
			else
			{
				Add(Books, Para(B->booksDone ? FString(TEXT("Done for this week.")) : FString(TEXT("Not done yet this week. Late books mean a fee and unhappy staff.")),
					B->booksDone ? ColGood : ColWarn));
			}
			if (B->booksByHand)
			{
				Add(Books, HintPara(TEXT("You sort each bank line into your own groups, as fine as you like. Nothing checks you: sloppy sorting just makes your reports misleading.")), 4.f);
				Add(Books, Button(B->books.open ? FString(TEXT("Worksheet open below")) : TEXT("Open this week's worksheet ") + TimeCost("do_books_hand"),
					[this, Id]() { Run(Sim()->openBooks(Id)); }, !B->booksDone && !B->books.open), 8.f);
			}
			else
			{
				Add(Books, HintPara(TEXT("Quick books sort into broad groups only (service, product, rent...).")), 4.f);
				Add(Books, Button(TEXT("Do them ") + TimeCost("do_books", bUseAssistant), [this, Id]() { Run(Sim()->doBooks(Id, bUseAssistant)); }, !B->booksDone), 8.f);
			}
		}
		Add(RightCol, Panel(Books, TEXT("Weekly books and payroll"), TEXT("due Sunday night")), 10.f);
	}

	// Permits
	{
		TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
		HeaderRow(Grid, {TEXT("Permit"), TEXT("Status"), TEXT("")});
		for (int32 Slot = 0; Slot < static_cast<int32>(B->permits.size()); ++Slot)
		{
			const gp::PermitState& P = B->permits[static_cast<size_t>(Slot)];
			const gp::PermitDef& Def = D.permits[static_cast<size_t>(P.permit)];
			const int32 DaysLeft = P.expires - W->today();
			Cell(Grid, 0, Slot + 1, Text(S(Def.name), 10));
			const bool bNever = P.expires == 0 && !P.pending;
			Cell(Grid, 1, Slot + 1, bNever ? Pill(FString::Printf(TEXT("Required, not applied (%d %s to process)"), Def.waitDays, Def.waitDays == 1 ? TEXT("day") : TEXT("days")), GPStyle::Bad)
				: P.pending ? Pill(TEXT("Ready ") + S(gp::formatDay(P.readyDay)), GPStyle::Warn)
				: Pill(TEXT("Until ") + S(gp::formatDay(P.expires)), DaysLeft <= 14 ? GPStyle::Bad : GPStyle::Good));
			Cell(Grid, 2, Slot + 1, Btn((bNever ? FString(TEXT("Apply ")) : FString(TEXT("Renew "))) + MS(gp::toCents(Def.cost)),
				[this, Id, Slot]() { Run(Sim()->renewPermit(Id, Slot, bUseAssistant)); }, GPStyle::EButton::Ghost, !P.pending && DaysLeft <= 60));
		}
		Add(RightCol, Panel(Grid, TEXT("Permits"), TimeCost("renew_permit", bUseAssistant) + TEXT(" to renew")), 10.f);
	}

	AddFill(TwoCols, LeftCol);
	AddFill(TwoCols, RightCol, 0.f);
	Add(Box, TwoCols, 8.f);
	if (!W->assetsFor(B->type).empty() || !B->assets.empty())
	{
		Add(Box, BuildAssetsPanel(*B), 10.f);
	}
	Add(Box, BuildNichePanel(*B), 10.f);
	Add(Box, BuildCashPanel(*B), 10.f);

	// Your books: the owner's groups with 30-day totals, and the worksheet when open.
	if (!B->bookGroups.empty())
	{
		const FString PickKey = FString::Printf(TEXT("books_grp_%d"), Id);
		const int32 Pick = Inputs.Contains(PickKey) ? FCString::Atoi(*Inputs.FindRef(PickKey)) : -1;
		const std::vector<gp::Money> Totals = W->bookTotals(*B, W->today() - 29, W->today());
		TSharedRef<SVerticalBox> Tree = Column();
		// Depth-first walk so children sit under their parent.
		TFunction<void(int32, int32)> Walk = [&](int32 Parent, int32 Depth)
		{
			for (int32 G = 0; G < static_cast<int32>(B->bookGroups.size()); ++G)
			{
				const gp::BookGroup& Grp = B->bookGroups[static_cast<size_t>(G)];
				if (Grp.parent != Parent)
				{
					continue;
				}
				TSharedRef<SHorizontalBox> Row = HBox();
				AddRow(Row, SNew(SBox).WidthOverride(16.f * static_cast<float>(Depth))[SNullWidget::NullWidget], 0.f);
				AddRow(Row, Btn(S(Grp.name), [this, PickKey, G]() { Inputs.Add(PickKey, FString::FromInt(G)); bNeedsRebuild = true; },
					Pick == G ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip), 8.f);
				AddRow(Row, Text(M(Totals[static_cast<size_t>(G)]), Depth == 0 ? 11 : 10, Depth == 0, Totals[static_cast<size_t>(G)] >= 0 ? ColText : ColDim), 0.f);
				Add(Tree, Row, 2.f);
				if (Depth < 6)
				{
					Walk(G, Depth + 1);
				}
			}
		};
		Walk(-1, 0);
		if (Totals.back() != 0)
		{
			Add(Tree, Text(FString::Printf(TEXT("Unsorted  %s"), *M(Totals.back())), 10, false, ColWarn), 4.f);
		}
		const FString NewKey = FString::Printf(TEXT("books_new_%d"), Id);
		TSharedRef<SHorizontalBox> AddRowBox = HBox();
		AddRow(AddRowBox, Input(NewKey, TEXT("New group name"), 200.f), 6.f);
		AddRow(AddRowBox, Button(Pick >= 0 ? TEXT("Add inside selected") : TEXT("Add at top level"), [this, Id, NewKey, Pick]()
		{
			Run(Sim()->addBookGroup(Id, Std(InputValue(NewKey)), Pick));
			Inputs.Remove(NewKey);
		}), 0.f);
		Add(Tree, AddRowBox, 8.f);
		Add(Tree, HintPara(TEXT("Select a group, then click lines in the worksheet to put them there. Add sub-groups such as Revenue > Service > Men's cut.")), 4.f);

		TSharedRef<SHorizontalBox> BooksRow = HBox();
		AddFill(BooksRow, Panel(Tree, TEXT("Your books"), TEXT("last 30 days, by your groups")));
		if (B->books.open)
		{
			const gp::BookWorksheet& WS = B->books;
			auto GroupName = [B](int32 G) -> FString
			{
				FString Name;
				for (int32 Guard = 0; G >= 0 && G < static_cast<int32>(B->bookGroups.size()) && Guard < 8; ++Guard)
				{
					Name = S(B->bookGroups[static_cast<size_t>(G)].name) + (Name.IsEmpty() ? FString() : TEXT(" > ") + Name);
					G = B->bookGroups[static_cast<size_t>(G)].parent;
				}
				return Name.IsEmpty() ? FString(TEXT("unsorted")) : Name;
			};
			TSharedRef<SVerticalBox> Sheet = Column();
			TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
			HeaderRow(Grid, {TEXT("Date"), TEXT("Bank line"), TEXT("Amount"), TEXT("Group")});
			int32 Sorted = 0;
			for (int32 It = 0; It < static_cast<int32>(WS.items.size()); ++It)
			{
				const gp::BookItem& Line = WS.items[static_cast<size_t>(It)];
				Sorted += Line.chosen >= 0 ? 1 : 0;
				const int32 R = It + 1;
				Cell(Grid, 0, R, Text(S(gp::isoDay(Line.day)), 10, false, ColDim));
				Cell(Grid, 1, R, Text(S(Line.memo), 10));
				Cell(Grid, 2, R, Text(M(Line.amount), 10, false, Line.amount >= 0 ? ColGood : ColText));
				Cell(Grid, 3, R, Btn(GroupName(Line.chosen), [this, Id, It, Pick]() { Run(Sim()->sortBookItem(Id, It, Pick)); },
					Line.chosen >= 0 ? GPStyle::EButton::Secondary : GPStyle::EButton::Ghost));
			}
			Add(Sheet, Grid, 6.f);
			Add(Sheet, PrimaryButton(FString::Printf(TEXT("File the books (%d of %d sorted)"), Sorted, static_cast<int32>(WS.items.size())), [this, Id]() { Run(Sim()->fileBooks(Id)); }), 8.f);
			AddFill(BooksRow, Panel(Sheet, TEXT("This week's bank lines"), S(gp::isoDay(WS.from)) + TEXT(" to ") + S(gp::isoDay(WS.to))), 0.f);
		}
		Add(Box, BooksRow, 10.f);
	}

	// Supplier
	{
		TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
		HeaderRow(Grid, {TEXT("Supplier"), TEXT("Prices"), TEXT("Quality"), TEXT("Delivery"), TEXT("On time"), TEXT(""), TEXT("")});
		int32 RowIndex = 0;
		for (int32 Si = 0; Si < static_cast<int32>(D.suppliers.size()); ++Si)
		{
			const gp::SupplierDef& Def = D.suppliers[static_cast<size_t>(Si)];
			if (Def.typeId != Type.id || !Def.generalist())
			{
				continue;
			}
			++RowIndex;
			const bool bCurrent = B->supplier == Si;
			TSharedRef<SHorizontalBox> NameCell = HBox();
			AddRow(NameCell, Text(S(Def.name), 11, bCurrent, bCurrent ? FLinearColor::White : ColText));
			if (bCurrent)
			{
				AddRow(NameCell, Pill(B->exclusive ? TEXT("Exclusive") : TEXT("Current"), GPStyle::Accent));
			}
			Cell(Grid, 0, RowIndex, NameCell);
			Cell(Grid, 1, RowIndex, Text(FString::Printf(TEXT("x%.2f"), Def.priceMult)));
			Cell(Grid, 2, RowIndex, Text(FString::Printf(TEXT("%.0f"), Def.quality * 100.0)));
			Cell(Grid, 3, RowIndex, Text(FString::Printf(TEXT("%d days"), Def.leadDays)));
			Cell(Grid, 4, RowIndex, Text(Pct(Def.reliability)));
			Cell(Grid, 5, RowIndex, Btn(TEXT("Use"), [this, Id, Si]() { Run(Sim()->chooseSupplier(Id, Si, false, bUseAssistant)); }, GPStyle::EButton::Ghost,
				!(bCurrent && !B->exclusive)));
			Cell(Grid, 6, RowIndex, Btn(FString::Printf(TEXT("Exclusive: -%.0f%% cost"), Def.exclusiveDiscount * 100.0),
				[this, Id, Si]() { Run(Sim()->chooseSupplier(Id, Si, true, bUseAssistant)); }, GPStyle::EButton::Ghost, !(bCurrent && B->exclusive)));
		}
		Add(Box, Panel(Grid, TEXT("Suppliers"), TimeCost("choose_supplier", bUseAssistant) + TEXT(" to review offers and switch")), 10.f);
	}
	return Box;
}

// ---------------------------------------------------------------------------------------
// Products and stock
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildProducts()
{
	gp::World* W = Sim();
	gp::Business* B = Selected();
	if (!B)
	{
		return BuildNoBusiness();
	}
	const gp::GameData& D = W->data;
	const gp::BusinessTypeDef& Type = D.types[static_cast<size_t>(B->type)];
	const gp::Id Id = B->id;
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, BuildBusinessPicker());
	Add(Box, Heading(TEXT("Products, stock and ordering"), S(B->name)), 4.f);
	Add(Box, HintPara(FString::Printf(TEXT("Price changes cost %s each and apply from today. Stock rules run at midnight. Orders to one supplier on one day travel together: "
		"they share the bulk discount and one delivery fee."), *TimeCost("set_price"))));

	// Prices
	{
		TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
		HeaderRow(Grid, {TEXT("Product"), TEXT("Cost"), TEXT("Price"), TEXT(""), TEXT("Market avg"), TEXT("Margin"), TEXT("Sells a day")});
		for (int32 P = 0; P < static_cast<int32>(Type.products.size()); ++P)
		{
			const gp::ProductDef& Def = Type.products[static_cast<size_t>(P)];
			const gp::ProductState& State = B->products[static_cast<size_t>(P)];
			const double Cost = W->supplierUnitCost(*B, P, W->supplierFor(*B, P));
			const double Margin = State.price > 0 ? 1.0 - Cost / State.price : 0.0;
			const int32 R = P + 1;
			const FString PriceKey = FString::Printf(TEXT("price_%d_%d"), Id, P);
			Cell(Grid, 0, R, SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))[SNew(SGrandPlanProductIcon).Name(S(Def.name)).Size(22.f).Color(GPStyle::TypeColor(B->type))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(S(Def.name) + (Def.billing == 1 ? TEXT("  (per month, billed on the 1st)") : (Def.billing == 2 ? TEXT("  (paid at closing, if it closes)") : TEXT(""))))]);
			Cell(Grid, 1, R, Text(TEXT("$") + Dollars(Cost), 11, false, ColDim));
			Cell(Grid, 2, R, Input(PriceKey, Dollars(State.price), 70.f));
			Cell(Grid, 3, R, Button(TEXT("Set"), [this, Id, P, PriceKey]() { Run(Sim()->setPrice(Id, P, InputNumber(PriceKey))); Inputs.Remove(PriceKey); }));
			Cell(Grid, 4, R, Text(TEXT("$") + Dollars(W->marketPrice(B->type, P)), 11, false, ColDim));
			Cell(Grid, 5, R, Text(Pct(Margin), 11, false, Margin < 0.2 ? ColBad : ColText));
			Cell(Grid, 6, R, Text(Def.stocked ? Num(State.avgDaily) : FString(TEXT("service")), 10, false, ColDim));
		}
		Add(Box, Panel(Grid, TEXT("Prices")), 10.f);
	}

	// Stock and rules
	std::vector<int32> Stocked;
	for (int32 P = 0; P < static_cast<int32>(Type.products.size()); ++P)
	{
		if (Type.products[static_cast<size_t>(P)].stocked)
		{
			Stocked.push_back(P);
		}
	}
	if (Stocked.empty())
	{
		Add(Box, Panel(HintPara(TEXT("Everything here is a service: nothing to stock or order.")), TEXT("Stock")), 10.f);
		return Box;
	}
	std::vector<int32> TypeSuppliers;
	for (int32 Si = 0; Si < static_cast<int32>(D.suppliers.size()); ++Si)
	{
		if (D.suppliers[static_cast<size_t>(Si)].typeId == Type.id && D.suppliers[static_cast<size_t>(Si)].generalist())
		{
			TypeSuppliers.push_back(Si);
		}
	}
	{
		TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
		HeaderRow(Grid, {TEXT("Product"), TEXT("In stock"), TEXT("Expires in 2 days"), TEXT("Thrown out"), TEXT("Days left"), TEXT("Shelf life"), TEXT("Buy from"), TEXT("Rule"), TEXT(""), TEXT(""), TEXT("")});
		int32 R = 0;
		for (const int32 P : Stocked)
		{
			++R;
			const gp::ProductDef& Def = Type.products[static_cast<size_t>(P)];
			const gp::ProductState& State = B->products[static_cast<size_t>(P)];
			const double Expiring = State.expiringWithin(W->today(), 2);
			const double DaysLeft = State.avgDaily > 0.01 ? State.stock() / State.avgDaily : 99.0;
			const int32 Sup = W->supplierFor(*B, P);
			Cell(Grid, 0, R, SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))[SNew(SGrandPlanProductIcon).Name(S(Def.name)).Size(22.f).Color(GPStyle::TypeColor(B->type))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(S(Def.name))]);
			Cell(Grid, 1, R, Text(Num(State.stock()) + (State.onOrder > 0 ? FString::Printf(TEXT("  +%s coming"), *Num(State.onOrder)) : FString())));
			Cell(Grid, 2, R, Text(Expiring > 0 ? Num(Expiring) : FString(TEXT("-")), 10, false, Expiring > State.avgDaily * 2.0 && Expiring > 0 ? ColBad : ColDim));
			Cell(Grid, 3, R, Text(State.spoiledToday > 0 ? Num(State.spoiledToday) + TEXT(" last night") : FString(TEXT("-")), 10, false, State.spoiledToday > 0 ? ColBad : ColDim));
			Cell(Grid, 4, R, Text(DaysLeft >= 99.0 ? FString(TEXT("-")) : FString::Printf(TEXT("%.1f"), DaysLeft), 10, false, DaysLeft < 1.5 ? ColBad : ColText));
			Cell(Grid, 5, R, Text(Def.shelfLifeDays >= 365 ? FString(TEXT("long")) : FString::Printf(TEXT("%d days"), Def.shelfLifeDays), 10, false, Def.shelfLifeDays <= 7 ? GPStyle::Warn : ColDim));
			// Supplier: click to move this product to the next supplier.
			int32 NextSup = Sup;
			const std::vector<int> ForP = W->suppliersFor(B->type, P);
			for (size_t K = 0; K < ForP.size(); ++K)
			{
				if (ForP[K] == Sup)
				{
					NextSup = ForP[(K + 1) % ForP.size()];
				}
			}
			Cell(Grid, 6, R, Btn(S(D.suppliers[static_cast<size_t>(Sup)].name) + (Sup == B->supplier ? FString(TEXT("")) : FString(TEXT(" *"))),
				[this, Id, P, NextSup]() { Run(Sim()->setProductSupplier(Id, P, NextSup)); }, GPStyle::EButton::Ghost, ForP.size() > 1));
			const int32 NextMode = (State.ruleMode + 1) % 3;
			const TCHAR* ModeNames[] = {TEXT("Manual only"), TEXT("When low"), TEXT("Every N days")};
			Cell(Grid, 7, R, Btn(ModeNames[FMath::Clamp(State.ruleMode, 0, 2)], [this, Id, P, NextMode, Every = State.everyDays]() { Run(Sim()->setOrderRule(Id, P, NextMode, Every)); },
				GPStyle::EButton::Secondary));
			if (State.ruleMode == 1)
			{
				const FString PointKey = FString::Printf(TEXT("rp_%d_%d"), Id, P);
				const FString UpKey = FString::Printf(TEXT("up_%d_%d"), Id, P);
				TSharedRef<SHorizontalBox> RuleRow = HBox();
				AddRow(RuleRow, Text(TEXT("at"), 10, false, ColDim), 4.f);
				AddRow(RuleRow, Input(PointKey, Num(State.reorderPoint), 52.f), 4.f);
				AddRow(RuleRow, Text(TEXT("up to"), 10, false, ColDim), 4.f);
				AddRow(RuleRow, Input(UpKey, Num(State.orderUpTo), 52.f), 0.f);
				Cell(Grid, 8, R, RuleRow);
				Cell(Grid, 9, R, Button(TEXT("Save"), [this, Id, P, PointKey, UpKey]()
				{
					Run(Sim()->setReorderRule(Id, P, InputNumber(PointKey), InputNumber(UpKey)));
					Inputs.Remove(PointKey);
					Inputs.Remove(UpKey);
				}));
			}
			else if (State.ruleMode == 2)
			{
				const FString EveryKey = FString::Printf(TEXT("ev_%d_%d"), Id, P);
				TSharedRef<SHorizontalBox> RuleRow = HBox();
				AddRow(RuleRow, Text(TEXT("every"), 10, false, ColDim), 4.f);
				AddRow(RuleRow, Input(EveryKey, FString::FromInt(State.everyDays), 40.f), 4.f);
				AddRow(RuleRow, Text(TEXT("days"), 10, false, ColDim), 0.f);
				Cell(Grid, 8, R, RuleRow);
				Cell(Grid, 9, R, Button(TEXT("Save"), [this, Id, P, EveryKey]()
				{
					Run(Sim()->setOrderRule(Id, P, 2, static_cast<int>(InputNumber(EveryKey))));
					Inputs.Remove(EveryKey);
				}));
			}
			else
			{
				Cell(Grid, 8, R, Text(TEXT("you order by hand"), 10, false, ColDim));
			}
		}
		Add(Box, Panel(Grid, TEXT("Stock and standing rules"), TEXT("click the supplier to switch, the rule to change it")), 10.f);
		Add(Box, HintPara(TEXT("When low: order up to a level once stock plus orders falls to a point. Every N days: order enough to last until the next delivery, from recent sales. "
			"Big orders earn bulk prices but fresh food expires and is thrown out at cost; small frequent orders waste less but pay more and pay delivery.")), 6.f);
	}

	// Order desk: quote before you buy.
	{
		TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
		HeaderRow(Grid, {TEXT("Product"), TEXT("Quantity"), TEXT("From"), TEXT("Unit price"), TEXT("Bulk"), TEXT("Delivery"), TEXT("Total"), TEXT("Arrives"), TEXT("")});
		int32 R = 0;
		for (const int32 P : Stocked)
		{
			++R;
			const gp::ProductDef& Def = Type.products[static_cast<size_t>(P)];
			const FString OrderKey = FString::Printf(TEXT("ord_%d_%d"), Id, P);
			const FString FromKey = FString::Printf(TEXT("from_%d_%d"), Id, P);
			int32 From = Inputs.Contains(FromKey) ? FCString::Atoi(*Inputs.FindRef(FromKey)) : W->supplierFor(*B, P);
			if (!W->supplies(From, B->type, P))
			{
				From = W->supplierFor(*B, P);
			}
			const std::vector<int> FromList = W->suppliersFor(B->type, P);
			int32 NextFrom = From;
			for (size_t K = 0; K < FromList.size(); ++K)
			{
				if (FromList[K] == From)
				{
					NextFrom = FromList[(K + 1) % FromList.size()];
				}
			}
			const gp::SupplierDef& FromDef = D.suppliers[static_cast<size_t>(From)];
			Cell(Grid, 0, R, Text(S(Def.name)));
			Cell(Grid, 1, R, Input(OrderKey, TEXT("0"), 60.f));
			Cell(Grid, 2, R, Btn(FString::Printf(TEXT("%s  (%d of %d)"), *S(FromDef.name), static_cast<int32>(std::find(FromList.begin(), FromList.end(), From) - FromList.begin()) + 1,
				static_cast<int32>(FromList.size())), [this, FromKey, NextFrom]() { Inputs.Add(FromKey, FString::FromInt(NextFrom)); bNeedsRebuild = true; },
				GPStyle::EButton::Ghost, FromList.size() > 1));
			// The quote follows the quantity as it is typed.
			auto Quote = [this, Id, P, OrderKey, From]() { return Sim()->quoteOrder(Id, P, InputNumber(OrderKey), From); };
			auto Live = [](TFunction<FString()> Make) -> TSharedRef<SWidget>
			{
				return SNew(STextBlock).Font(GPStyle::Font(10)).ColorAndOpacity(GPStyle::Text).Text_Lambda([Make]() { return FText::FromString(Make()); });
			};
			Cell(Grid, 3, R, Live([Quote]() { return TEXT("$") + Dollars(Quote().unitCost); }));
			Cell(Grid, 4, R, Live([Quote]()
			{
				const gp::OrderQuote Q = Quote();
				return Q.discount > 0 ? FString::Printf(TEXT("-%.0f%%"), Q.discount * 100.0)
					: (Q.nextTierAt > 0 ? FString::Printf(TEXT("-%.0f%% at %s"), Q.nextTierDisc * 100.0, *MS(gp::toCents(Q.nextTierAt))) : FString(TEXT("-")));
			}));
			Cell(Grid, 5, R, Live([Quote]() { const gp::OrderQuote Q = Quote(); return Q.deliveryFee > 0 ? TEXT("$") + Dollars(Q.deliveryFee) : FString(TEXT("free")); }));
			Cell(Grid, 6, R, Live([Quote]() { const gp::OrderQuote Q = Quote(); return Q.qty > 0 ? M(gp::toCents(Q.total)) : FString(TEXT("-")); }));
			Cell(Grid, 7, R, Live([Quote]() { return S(gp::isoDay(Quote().arrives)); }));
			Cell(Grid, 8, R, Button(TEXT("Order ") + TimeCost("order_stock", bUseAssistant), [this, Id, P, OrderKey, From]()
			{
				Run(Sim()->orderStock(Id, P, InputNumber(OrderKey), bUseAssistant, From));
				Inputs.Remove(OrderKey);
			}));
		}
		Add(Box, Panel(Grid, TEXT("Order desk"), TEXT("type a quantity to see the price; click the supplier to compare")), 10.f);
	}

	// Supplier price sheets
	{
		TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
		HeaderRow(Grid, {TEXT("Supplier"), TEXT("Prices"), TEXT("Quality"), TEXT("Lead time"), TEXT("On time"), TEXT("Delivery fee"), TEXT("Bulk tier 1"), TEXT("Bulk tier 2"), TEXT("Carries")});
		int32 R = 0;
		std::vector<int32> Sheet = TypeSuppliers;
		for (const int32 P : Stocked)
		{
			for (const int Si : W->suppliersFor(B->type, P))
			{
				if (!D.suppliers[static_cast<size_t>(Si)].generalist())
				{
					Sheet.push_back(Si);
				}
			}
		}
		for (const int32 Si : Sheet)
		{
			++R;
			const gp::SupplierDef& Def = D.suppliers[static_cast<size_t>(Si)];
			FString Carries = TEXT("everything");
			if (!Def.generalist())
			{
				Carries.Reset();
				for (size_t Pi = 0; Pi < Type.products.size(); ++Pi)
				{
					if (Def.carries(Type.products[Pi].id))
					{
						Carries += (Carries.IsEmpty() ? FString() : FString(TEXT(", "))) + S(Type.products[Pi].name);
					}
				}
			}
			Cell(Grid, 8, R, Text(Carries, 10, false, Def.generalist() ? ColDim : ColText));
			Cell(Grid, 0, R, Text(S(Def.name), 11, Si == B->supplier));
			Cell(Grid, 1, R, Text(FString::Printf(TEXT("x%.2f"), Def.priceMult)));
			Cell(Grid, 2, R, Text(FString::Printf(TEXT("%.0f"), Def.quality * 100.0)));
			Cell(Grid, 3, R, Text(FString::Printf(TEXT("%d days"), Def.leadDays)));
			Cell(Grid, 4, R, Text(Pct(Def.reliability)));
			Cell(Grid, 5, R, Text(Def.deliveryFee <= 0 ? FString(TEXT("none")) : FString::Printf(TEXT("$%.0f, free over %s"), Def.deliveryFee, *MS(gp::toCents(Def.freeOver))), 10, false, ColDim));
			Cell(Grid, 6, R, Text(FString::Printf(TEXT("-%.0f%% over %s"), Def.bulk1Disc * 100.0, *MS(gp::toCents(Def.bulk1Over))), 10, false, ColDim));
			Cell(Grid, 7, R, Text(FString::Printf(TEXT("-%.0f%% over %s"), Def.bulk2Disc * 100.0, *MS(gp::toCents(Def.bulk2Over))), 10, false, ColDim));
		}
		Add(Box, Panel(Grid, TEXT("Supplier price sheets"), TEXT("full-line suppliers first, then specialists for single products")), 10.f);
	}

	// Incoming deliveries
	{
		TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
		HeaderRow(Grid, {TEXT("Arrives"), TEXT("Supplier"), TEXT("Product"), TEXT("Quantity"), TEXT("Unit price"), TEXT("Value")});
		int32 R = 0;
		for (const gp::Order& O : W->orders)
		{
			if (O.business != Id)
			{
				continue;
			}
			++R;
			Cell(Grid, 0, R, Text(S(gp::isoDay(O.arrives)), 10, false, ColDim));
			Cell(Grid, 1, R, Text(S(D.suppliers[static_cast<size_t>(O.supplier)].name), 10));
			Cell(Grid, 2, R, Text(S(Type.products[static_cast<size_t>(O.product)].name), 10));
			Cell(Grid, 3, R, Text(Num(O.qty)));
			Cell(Grid, 4, R, Text(TEXT("$") + Dollars(O.unitCost), 10, false, O.unitCost < O.listCost ? GPStyle::Good : ColText));
			Cell(Grid, 5, R, Text(M(gp::toCents(O.qty * O.unitCost))));
		}
		if (R == 0)
		{
			Cell(Grid, 0, 1, Text(TEXT("Nothing on the way."), 10, false, ColDim));
		}
		Add(Box, Panel(Grid, TEXT("On the way"), TEXT("paid on delivery")), 10.f);
	}
	return Box;
}

// ---------------------------------------------------------------------------------------
// Staff
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildStaff()
{
	gp::World* W = Sim();
	gp::Business* B = Selected();
	if (!B)
	{
		return BuildNoBusiness();
	}
	const gp::GameData& D = W->data;
	const gp::Id Id = B->id;
	const int32 CoreRole = D.roleIndex(D.types[static_cast<size_t>(B->type)].staffRole);
	const int32 AssistantRole = D.roleIndex("assistant");
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, BuildBusinessPicker());
	Add(Box, Heading(TEXT("Staff"), S(B->name)), 4.f);

	int32 Scheduled = 0;
	for (const gp::Id Pid : B->staff)
	{
		for (const gp::Shift& Sh : W->people[static_cast<size_t>(Pid)].shifts)
		{
			Scheduled += Sh.works() ? 1 : 0;
		}
	}
	Add(Box, HintPara(FString::Printf(TEXT("Expected demand needs about %d shifts a week; %d are scheduled. Shifts are typed as start-end hours, for example 9-17, or - for a day off."),
		W->shiftsNeeded(*B), Scheduled)));
	TSharedRef<SHorizontalBox> Actions = SNew(SHorizontalBox);
	auto IsPosted = [W, Id](int32 Role)
	{
		for (const gp::JobPosting& Posting : W->postings)
		{
			if (Posting.business == Id && Posting.role == Role)
			{
				return true;
			}
		}
		return false;
	};
	const bool bCorePosted = IsPosted(CoreRole);
	const bool bAssistantPosted = IsPosted(AssistantRole);
	const FString CoreName = S(D.roles[static_cast<size_t>(CoreRole)].name);
	AddRow(Actions, bCorePosted ? Btn(FString::Printf(TEXT("Posted: %s, applicants arrive overnight"), *CoreName), []() {}, GPStyle::EButton::Ghost, false)
		: Button(FString::Printf(TEXT("Post a job: %s "), *CoreName) + TimeCost("post_job", bUseAssistant),
		[this, Id, CoreRole]() { Run(Sim()->postJob(Id, CoreRole, bUseAssistant)); }));
	AddRow(Actions, bAssistantPosted ? Btn(TEXT("Posted: assistant, applicants arrive overnight"), []() {}, GPStyle::EButton::Ghost, false)
		: Button(TEXT("Post a job: assistant ") + TimeCost("post_job", bUseAssistant),
		[this, Id, AssistantRole]() { Run(Sim()->postJob(Id, AssistantRole, bUseAssistant)); }));
	AddRow(Actions, Button(TEXT("Build the schedule for me ") + TimeCost("auto_schedule", bUseAssistant), [this, Id]() {
		Run(Sim()->autoSchedule(Id, bUseAssistant));
		// Put the new schedule into the shift boxes, so they show it and Save cannot write the old one back.
		// (Removing the keys does not work: a box still on screen writes its empty text straight back.)
		if (const gp::World* W = Sim())
		{
			for (const gp::Id Pid : W->businesses[static_cast<size_t>(Id)].staff)
			{
				const gp::Employee& E = W->people[static_cast<size_t>(Pid)];
				for (int32 Wd = 0; Wd < gp::kDaysPerWeek; ++Wd)
				{
					Inputs.Add(FString::Printf(TEXT("shift_%d_%d"), Pid, Wd), ShiftText(E.shifts[static_cast<size_t>(Wd)]));
				}
			}
		}
	}));
	Add(Box, Actions);

	// Team
	TSharedRef<SGridPanel> Team = SNew(SGridPanel);
	const TCHAR* Headers[] = {TEXT("Name"), TEXT("Role"), TEXT("Skill"), TEXT("Wage $/h"), TEXT(""), TEXT("Morale"), TEXT("Fatigue"), TEXT("Loyalty"),
		TEXT("Mon"), TEXT("Tue"), TEXT("Wed"), TEXT("Thu"), TEXT("Fri"), TEXT("Sat"), TEXT("Sun"), TEXT("Hours/wk"), TEXT(""), TEXT("")};
	for (int32 C = 0; C < static_cast<int32>(UE_ARRAY_COUNT(Headers)); ++C)
	{
		HeaderCell(Team, C, Headers[C]);
	}
	int32 Row = 0;
	double TeamHours = 0.0;
	double TeamWeekly = 0.0;
	for (const gp::Id Pid : B->staff)
	{
		const gp::Employee& E = W->people[static_cast<size_t>(Pid)];
		++Row;
		const FString WageKey = FString::Printf(TEXT("wage_%d"), Pid);
		// The name opens their file and contract (terms, benefits, notes).
		Cell(Team, 0, Row, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))[SNew(SGrandPlanFace).Seed(static_cast<int32>(Pid)).Size(26.f).Mood(static_cast<float>(E.morale))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(S(E.name) + (E.specialist ? TEXT(" *") : TEXT("")) + (E.rank > 0 ? TEXT(" (") + S(gp::rankName(E.rank)) + TEXT(")") : FString()), [this, Pid]()
		{
			PersonFile = Pid;
			bNeedsRebuild = true;
		})]);
		Cell(Team, 1, Row, Text(S(D.roles[static_cast<size_t>(E.role)].name), 10, false, ColDim));
		Cell(Team, 2, Row, Text(FString::Printf(TEXT("%.0f-%.0f"), E.shownLo * 100.0, E.shownHi * 100.0)));
		Cell(Team, 3, Row, Input(WageKey, Dollars(E.wage), 60.f));
		Cell(Team, 4, Row, Button(TEXT("Set"), [this, Pid, WageKey]() { Run(Sim()->setWage(Pid, InputNumber(WageKey))); Inputs.Remove(WageKey); }));
		Cell(Team, 5, Row, Text(Pct(E.morale), 11, false, E.morale < 0.4 ? ColBad : ColText));
		Cell(Team, 6, Row, Text(Pct(E.fatigue), 11, false, E.fatigue > 0.5 ? ColBad : ColText));
		Cell(Team, 7, Row, Text(Pct(E.loyalty)));
		TArray<FString> ShiftKeys;
		for (int32 Wd = 0; Wd < gp::kDaysPerWeek; ++Wd)
		{
			const FString Key = FString::Printf(TEXT("shift_%d_%d"), Pid, Wd);
			ShiftKeys.Add(Key);
			if (E.role == AssistantRole)
			{
				Cell(Team, 8 + Wd, Row, Text(Wd < 5 ? TEXT("office") : TEXT("-"), 10, false, ColDim));
			}
			else
			{
				Cell(Team, 8 + Wd, Row, Input(Key, ShiftText(E.shifts[static_cast<size_t>(Wd)]), 56.f));
			}
		}
		{
			const double Hours = E.role == AssistantRole ? 40.0 : W->weeklyHours(E);
			const int32 MaxH = E.terms.maxHoursWeek;
			Cell(Team, 15, Row, Text(FString::Printf(TEXT("%.0f h / %d"), Hours, MaxH), 10, Hours > MaxH, Hours > MaxH ? ColBad : (Hours > 40.0 ? ColWarn : ColText)));
			TeamHours += Hours;
			TeamWeekly += Hours * E.wage + FMath::Max(0.0, Hours - 40.0) * E.wage * (E.terms.overtimeMult - 1.0);
		}
		if (E.role != AssistantRole)
		{
			Cell(Team, 16, Row, Button(TEXT("Save"), [this, Pid, ShiftKeys]()
			{
				gp::World* Wn = Sim();
				const gp::Employee* Person = Wn->findEmployee(Pid);
				if (!Person)
				{
					return;
				}
				for (int32 Wd = 0; Wd < gp::kDaysPerWeek; ++Wd)
				{
					int32 Start = 0;
					int32 End = 0;
					if (!ParseShift(InputValue(ShiftKeys[Wd]), Start, End))
					{
						Run(gp::CommandResult::fail("Shifts look like 9-17, or - for a day off."));
						return;
					}
					const gp::Shift& Current = Person->shifts[static_cast<size_t>(Wd)];
					if (Current.start != Start || Current.end != End)
					{
						const gp::CommandResult R = Wn->setShift(Pid, Wd, Start, End);
						Run(R);
						if (!R.ok)
						{
							return;
						}
					}
				}
				for (const FString& Key : ShiftKeys)
				{
					Inputs.Remove(Key);
				}
			}));
		}
		Cell(Team, 17, Row, Button(TEXT("Let go ") + TimeCost("fire"), [this, Pid]() { Run(Sim()->fire(Pid)); }));
	}
	if (Row == 0)
	{
		Cell(Team, 0, 1, Text(TEXT("Nobody yet."), 11, false, ColDim));
	}
	// The row is wide (seven shift days plus actions): scroll sideways rather than clip "Let go".
	Add(Box, Panel(SNew(SScrollBox).Orientation(Orient_Horizontal) + SScrollBox::Slot()[Team], TEXT("Team"),
		FString::Printf(TEXT("%.0f hours a week scheduled, about %s in wages; hours past each contract's max show red"), TeamHours, *MS(gp::toCents(TeamWeekly)))), 10.f);
	Add(Box, BuildStaffManagePanel(*B), 10.f);
	Add(Box, BuildStaffDevelopPanel(*B), 10.f);

	// Candidates
	TSharedRef<SVerticalBox> CandBox = Column();
	TSharedRef<SGridPanel> Cands = SNew(SGridPanel);
	const TCHAR* CandHeaders[] = {TEXT("Name"), TEXT("Role"), TEXT("Skill (what you know)"), TEXT("Asks $/h"), TEXT("Learned"), TEXT("Their last answer"), TEXT("")};
	for (int32 C = 0; C < static_cast<int32>(UE_ARRAY_COUNT(CandHeaders)); ++C)
	{
		HeaderCell(Cands, C, CandHeaders[C]);
	}
	Row = 0;
	for (const gp::Id Pid : B->candidates)
	{
		const gp::Employee& E = W->people[static_cast<size_t>(Pid)];
		++Row;
		const FString OfferKey = FString::Printf(TEXT("offer_%d"), Pid);
		Cell(Cands, 0, Row, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))[SNew(SGrandPlanFace).Seed(static_cast<int32>(E.id)).Size(26.f).Mood(0.55f)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(S(E.name) + (E.specialist ? TEXT(" (specialist)") : TEXT("")))]);
		Cell(Cands, 1, Row, Text(S(D.roles[static_cast<size_t>(E.role)].name), 10, false, ColDim));
		Cell(Cands, 2, Row, Text(FString::Printf(TEXT("%.0f-%.0f"), E.shownLo * 100.0, E.shownHi * 100.0)));
		Cell(Cands, 3, Row, Text(Dollars(E.expectedWage)));
		Cell(Cands, 4, Row, Text(FString::Printf(TEXT("%d notes%s%s"), static_cast<int32>(E.notes.size()), E.referencesChecked ? TEXT(", refs") : TEXT(""),
			E.backgroundChecked ? (E.redFlag ? TEXT(", RED FLAG") : TEXT(", clean")) : TEXT("")), 10, false, E.redFlag && E.backgroundChecked ? ColBad : ColDim));
		Cell(Cands, 5, Row, Text(E.lastAnswer.empty() ? FString(TEXT("-")) : S(E.lastAnswer), 10, false, ColDim));
		Cell(Cands, 6, Row, PrimaryButton(TEXT("Open file: interview and offer"), [this, Pid]()
		{
			PersonFile = Pid;
			bNeedsRebuild = true;
		}));
		(void)OfferKey;
		(void)Id;
	}
	if (Row == 0)
	{
		Cell(Cands, 0, 1, Text(TEXT("Post a job; people apply overnight."), 11, false, ColDim));
	}
	Add(CandBox, Cands);
	Add(Box, Panel(CandBox, TEXT("Candidates"), TEXT("people answer job posts overnight")), 10.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Finance
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildFinance()
{
	gp::World* W = Sim();
	gp::Business* B = Selected();
	if (!B)
	{
		return BuildNoBusiness();
	}
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, BuildBusinessPicker());
	Add(Box, Heading(TEXT("Finance"), S(B->name) + TEXT(": the numbers as your banker would see them")), 4.f);

	const gp::Day Today = W->today();
	const gp::Statement Now = W->statement(*B, Today - 29, Today);
	const gp::Statement Prev = W->statement(*B, Today - 59, Today - 30);
	const gp::CashForecast Fc = W->forecast(*B, 60);
	auto ShareOf = [](gp::Money Part, gp::Money Whole) { return Whole != 0 ? static_cast<double>(Part) / static_cast<double>(Whole) : 0.0; };
	auto Change = [](gp::Money Cur, gp::Money Old) -> FString
	{
		if (Old == 0)
		{
			return FString(TEXT("-"));
		}
		const double C = (static_cast<double>(Cur) - static_cast<double>(Old)) / FMath::Abs(static_cast<double>(Old));
		return FString::Printf(TEXT("%s %.0f%%"), C >= 0 ? TEXT("+") : TEXT("-"), FMath::Abs(C) * 100.0);
	};

	// Panels the player can reorder.
	const FString DefaultOrder = TEXT("kpi,bills,budget,pnl,costs,forecast,balance,charts,ledger");
	if (!Inputs.Contains(TEXT("fin_order")))
	{
		Inputs.Add(TEXT("fin_order"), DefaultOrder);
	}
	TArray<FString> Order;
	Inputs.FindRef(TEXT("fin_order")).ParseIntoArray(Order, TEXT(","));
	if (!Order.Contains(TEXT("budget")))
	{
		Order.Insert(TEXT("budget"), FMath::Min(1, Order.Num()));
	}
	if (!Order.Contains(TEXT("bills")))
	{
		Order.Insert(TEXT("bills"), FMath::Min(1, Order.Num()));
	}
	if (!Order.Contains(TEXT("costs")))
	{
		Order.Insert(TEXT("costs"), FMath::Min(4, Order.Num()));
	}
	auto Mover = [this, Order](int32 Index, int32 Dir)
	{
		TArray<FString> NewOrder = Order;
		const int32 Target = Index + Dir;
		if (Target >= 0 && Target < NewOrder.Num())
		{
			NewOrder.Swap(Index, Target);
			Inputs.Add(TEXT("fin_order"), FString::Join(NewOrder, TEXT(",")));
			bNeedsRebuild = true;
		}
	};

	for (int32 Pi = 0; Pi < Order.Num(); ++Pi)
	{
		const FString& Id = Order[Pi];
		TSharedRef<SVerticalBox> Content = Column();
		FString Title;
		FString Hint;
		if (Id == TEXT("kpi"))
		{
			Title = TEXT("Key figures, last 30 days");
			TArray<TSharedRef<SWidget>> Tiles;
			const double Gm = ShareOf(Now.gross, Now.revenue);
			const double Om = ShareOf(Now.operating, Now.revenue);
			Tiles.Add(Tile(TEXT("Sales"), MS(Now.revenue), Change(Now.revenue, Prev.revenue) + TEXT(" vs the 30 days before"), Now.revenue >= Prev.revenue ? GPStyle::Good : GPStyle::Bad));
			Tiles.Add(Tile(TEXT("Gross margin"), FString::Printf(TEXT("%.1f%%"), Gm * 100.0), TEXT("after cost of goods"), GPStyle::Muted, Gm >= 0.5 ? GPStyle::Good : (Gm >= 0.25 ? GPStyle::Text : GPStyle::Warn)));
			Tiles.Add(Tile(TEXT("Operating margin"), FString::Printf(TEXT("%.1f%%"), Om * 100.0), TEXT("after every running cost"), GPStyle::Muted, Om >= 0.08 ? GPStyle::Good : (Om >= 0 ? GPStyle::Warn : GPStyle::Bad)));
			Tiles.Add(Tile(TEXT("Net profit"), MS(Now.net), Change(Now.net, Prev.net), GPStyle::Muted, Now.net >= 0 ? GPStyle::Good : GPStyle::Bad));
			Tiles.Add(Tile(TEXT("Cash"), MS(B->ledger.cash()), Fc.runwayDays > 0 ? FString::Printf(TEXT("runs out in about %d days"), Fc.runwayDays) : FString(TEXT("no shortfall in 60 days")),
				Fc.runwayDays > 0 ? GPStyle::Bad : GPStyle::Good));
			Tiles.Add(Tile(TEXT("Break-even sales"), MS(Fc.breakEvenDaily) + TEXT("/day"), TEXT("covers every cost")));
			Add(Content, TileRow(Tiles), 0.f);
		}
		else if (Id == TEXT("bills"))
		{
			Title = TEXT("Bills calendar");
			Hint = TEXT("what is due over the next five weeks");
			Add(Content, BuildBillsCard(*B), 0.f);
		}
		else if (Id == TEXT("costs"))
		{
			Title = TEXT("Where the money goes");
			Hint = TEXT("last 30 days, grouped the way an accountant would");
			Add(Content, BuildCostsCard(Now), 0.f);
		}
		else if (Id == TEXT("budget"))
		{
			Title = TEXT("Monthly budget");
			Hint = TEXT("what each line may spend this month, and what it has");
			W->rollBudgetMonth(*B);
			const gp::Id BizId = B->id;
			int32 Year = 0, Month = 0, Dom = 0;
			gp::splitDay(Today, Year, Month, Dom);
			const int32 DaysIn = gp::daysInMonth(Year, Month);
			const double MonthShare = static_cast<double>(Dom) / static_cast<double>(DaysIn);
			gp::Money TotBudget = 0;
			gp::Money TotSpent = 0;
			for (int32 C = 0; C < gp::kBudgetCount; ++C)
			{
				const size_t Ci = static_cast<size_t>(C);
				const gp::Money Cap = B->budget[Ci];
				const gp::Money Spent = B->budgetSpent[Ci];
				TotBudget += Cap;
				TotSpent += Spent;
				const double Used = Cap > 0 ? static_cast<double>(Spent) / static_cast<double>(Cap) : 0.0;
				const FLinearColor BarColor = Cap <= 0 ? GPStyle::Faint : (Used > 1.0 ? GPStyle::Bad : (Used >= 0.8 || Used > MonthShare + 0.15 ? GPStyle::Warn : GPStyle::Good));
				const float Fill = static_cast<float>(FMath::Clamp(Cap > 0 ? Used : 0.0, 0.0, 1.0));
				TSharedRef<SHorizontalBox> Track = HBox();
				if (Fill > 0.f)
				{
					Track->AddSlot().FillWidth(Fill)[SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::White)).BorderBackgroundColor(BarColor).Padding(0.f)[SNew(SBox).HeightOverride(12.f)]];
				}
				if (Fill < 1.f)
				{
					Track->AddSlot().FillWidth(1.f - Fill)[SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::White)).BorderBackgroundColor(GPStyle::Surface2).Padding(0.f)[SNew(SBox).HeightOverride(12.f)]];
				}
				TSharedRef<SHorizontalBox> Row = HBox();
				Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(190.f)[Text(S(gp::budgetCategoryName(C)), 11, true)]];
				Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))[Track];
				const FString Status = Cap <= 0 ? FString::Printf(TEXT("%s spent, no budget"), *MS(Spent))
					: FString::Printf(TEXT("%s of %s (%.0f%%)"), *MS(Spent), *MS(Cap), Used * 100.0);
				Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(200.f)[Text(Status, 10, false, Used > 1.0 ? ColBad : ColText)]];
				const FString Key = FString::Printf(TEXT("bud_%d"), C);
				const FString Default = FString::Printf(TEXT("%.0f"), gp::toDollars(Cap)); // "Suggest" fills every line at once
				Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("$"), 10, false, ColDim)];
				Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(2.f, 0.f, 6.f, 0.f))[Input(Key, Default, 80.f)];
				Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[Btn(TEXT("Set"), [this, BizId, C, Key]()
				{
					Run(Sim()->setBudget(BizId, C, gp::toCents(InputNumber(Key))));
				})];
				Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(4.f, 0.f, 0.f, 0.f))[Btn(TEXT("Clear"), [this, BizId, C, Key]()
				{
					Inputs.Remove(Key);
					Run(Sim()->setBudget(BizId, C, 0));
				}, GPStyle::EButton::Ghost, Cap > 0)];
				Add(Content, Row, 6.f);
			}
			TSharedRef<SHorizontalBox> Foot = HBox();
			Foot->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Text(TotBudget > 0
				? FString::Printf(TEXT("%s spent of %s budgeted. %d of %d days of the month gone (%.0f%%)."), *MS(TotSpent), *MS(TotBudget), Dom, DaysIn, MonthShare * 100.0)
				: FString::Printf(TEXT("%s spent this month. Set a budget per line, or fill them all from recent spending."), *MS(TotSpent)), 10, false, ColDim)];
			Foot->AddSlot().AutoWidth().Padding(FMargin(8.f, 0.f, 0.f, 0.f))[Btn(TEXT("Suggest from recent spending"), [this, BizId]()
			{
				for (int32 C = 0; C < gp::kBudgetCount; ++C)
				{
					Inputs.Remove(FString::Printf(TEXT("bud_%d"), C));
				}
				Run(Sim()->suggestBudget(BizId));
			})];
			const bool bEnforce = B->budgetEnforce;
			Foot->AddSlot().AutoWidth().Padding(FMargin(8.f, 0.f, 0.f, 0.f))[Btn(bEnforce ? TEXT("Enforced: over-budget spending waits") : TEXT("Guide only: click to enforce"), [this, BizId, bEnforce]()
			{
				Run(Sim()->setBudgetEnforced(BizId, !bEnforce));
			}, bEnforce ? GPStyle::EButton::Primary : GPStyle::EButton::Secondary)];
			Add(Content, Foot, 6.f);
			Add(Content, HintPara(TEXT("Enforced budgets stop new orders, automatic reorders, ad days and repairs that would go over. Wages, rent, bills and tax are always paid. "
				"You get a note at 80% and at 100% of any line. Last month: ") + MS([&B]() { gp::Money T = 0; for (gp::Money V : B->budgetLastMonth) T += V; return T; }()) + TEXT(" spent in all.")), 4.f);
		}
		else if (Id == TEXT("pnl"))
		{
			Title = TEXT("Income statement");
			Hint = TEXT("last 30 days against the 30 before");
			TSharedRef<SGridPanel> G = SNew(SGridPanel).FillColumn(0, 1.f);
			HeaderRow(G, {TEXT(""), TEXT("Last 30 days"), TEXT("% of sales"), TEXT("Previous 30"), TEXT("Change")});
			struct FPl { const TCHAR* Name; gp::Money Cur; gp::Money Old; int32 Style; }; // 0 line, 1 subtotal, 2 total, 3 indented cost
			const FPl Rows[] = {
				{TEXT("Sales"), Now.revenue, Prev.revenue, 1},
				{TEXT("Cost of goods"), -Now.cogs, -Prev.cogs, 3},
				{TEXT("Gross profit"), Now.gross, Prev.gross, 1},
				{TEXT("Wages and payroll"), -Now.wages, -Prev.wages, 3},
				{TEXT("Rent"), -Now.rent, -Prev.rent, 3},
				{TEXT("Utilities"), -Now.utilities, -Prev.utilities, 3},
				{TEXT("Marketing"), -Now.marketing, -Prev.marketing, 3},
				{TEXT("Insurance"), -Now.insurance, -Prev.insurance, 3},
				{TEXT("Fees and permits"), -Now.feesPermits, -Prev.feesPermits, 3},
				{TEXT("Spoilage"), -Now.spoilage, -Prev.spoilage, 3},
				{TEXT("Other"), -Now.other, -Prev.other, 3},
				{TEXT("Operating expenses"), -Now.opex, -Prev.opex, 1},
				{TEXT("EBITDA"), Now.ebitda, Prev.ebitda, 1},
				{TEXT("Depreciation"), -Now.depreciation, -Prev.depreciation, 3},
				{TEXT("Operating income"), Now.operating, Prev.operating, 1},
				{TEXT("Interest"), -Now.interest, -Prev.interest, 3},
				{TEXT("Income tax"), -Now.tax, -Prev.tax, 3},
				{TEXT("Net income"), Now.net, Prev.net, 2}};
			int32 R = 0;
			for (const FPl& L : Rows)
			{
				++R;
				const bool bBold = L.Style == 1 || L.Style == 2;
				const FLinearColor Val = L.Style == 3 ? ColText : (L.Cur >= 0 ? (L.Style == 2 ? ColGood : FLinearColor::White) : ColBad);
				Cell(G, 0, R, Text((L.Style == 3 ? TEXT("    ") : TEXT("")) + FString(L.Name), L.Style == 2 ? 12 : 11, bBold, L.Style == 3 ? ColDim : FLinearColor::White));
				// Nothing on a line reads as a dash, not "$0.00".
				Cell(G, 1, R, Text(L.Cur == 0 ? FString(TEXT("-")) : M(L.Cur), L.Style == 2 ? 12 : 11, bBold, L.Cur == 0 ? ColDim : Val));
				Cell(G, 2, R, Text(Now.revenue != 0 ? FString::Printf(TEXT("%.1f%%"), ShareOf(L.Cur, Now.revenue) * 100.0) : FString(TEXT("-")), 10, false, ColDim));
				Cell(G, 3, R, Text(L.Old == 0 ? FString(TEXT("-")) : M(L.Old), 10, false, ColDim));
				const bool bBetter = L.Cur >= L.Old;
				Cell(G, 4, R, Text(Change(L.Cur, L.Old), 10, false, L.Old == 0 ? ColDim : (bBetter ? ColGood : ColBad)));
			}
			Add(Content, G, 0.f);
		}
		else if (Id == TEXT("forecast"))
		{
			Title = TEXT("Forecast");
			Hint = TEXT("next 60 days: season, weekdays, rent, insurance and loan payments");
			TArray<TSharedRef<SWidget>> Tiles;
			Tiles.Add(Tile(TEXT("Sales, next 30 days"), MS(Fc.revenue30), Change(Fc.revenue30, Now.revenue) + TEXT(" vs last 30")));
			Tiles.Add(Tile(TEXT("Cash flow, next 30 days"), MS(Fc.profit30), TEXT("before buying equipment"), GPStyle::Muted, Fc.profit30 >= 0 ? GPStyle::Good : GPStyle::Bad));
			Tiles.Add(Tile(TEXT("Lowest cash"), MS(Fc.low), S(gp::isoDay(Fc.lowDay)), GPStyle::Muted, Fc.low >= 0 ? GPStyle::Text : GPStyle::Bad));
			Add(Content, TileRow(Tiles), 8.f);
			TArray<float> Cash;
			TArray<FString> Labels;
			for (int32 K = 0; K < static_cast<int32>(Fc.cash.size()); ++K)
			{
				Cash.Add(static_cast<float>(gp::toDollars(Fc.cash[static_cast<size_t>(K)])));
				Labels.Add(FString::FromInt(gp::dayOfMonthOf(Today + K + 1)));
			}
			Add(Content, SNew(SGrandPlanBarChart).Values(Cash).Labels(Labels).Title(TEXT("Projected cash, day by day")).ValuePrefix(TEXT("$")).Height(170.f)
				.Color(Fc.low >= 0 ? GPStyle::Accent : GPStyle::Bad), 0.f);
		}
		else if (Id == TEXT("balance"))
		{
			Title = TEXT("Balance sheet");
			Hint = TEXT("today");
			const gp::Ledger& Lg = B->ledger;
			const gp::Money CashV = Lg.balance(gp::Account::Cash) + Lg.balance(gp::Account::CashOnHand);
			const gp::Money Inv = Lg.balance(gp::Account::Inventory);
			const gp::Money Rec = Lg.balance(gp::Account::Receivables);
			const gp::Money Equip = Lg.balance(gp::Account::Equipment) - Lg.balance(gp::Account::AccumulatedDepreciation);
			const gp::Money Dep = Lg.balance(gp::Account::Deposits);
			const gp::Money Current = CashV + Inv + Rec;
			const gp::Money Assets = Current + Equip + Dep;
			const gp::Money WagesOwed = Lg.balance(gp::Account::WagesPayable);
			const gp::Money TaxOwed = Lg.balance(gp::Account::SalesTaxPayable) + Lg.balance(gp::Account::IncomeTaxPayable);
			const gp::Money Loans = Lg.balance(gp::Account::LoansPayable);
			const gp::Money CurLiab = WagesOwed + TaxOwed;
			const gp::Money Liab = CurLiab + Loans;
			const gp::Money PaidIn = Lg.balance(gp::Account::OwnerEquity);
			const gp::Money Retained = Lg.lifetimeProfit();
			TSharedRef<SGridPanel> G = SNew(SGridPanel).FillColumn(0, 1.f).FillColumn(3, 1.f);
			struct FBs { const TCHAR* Name; gp::Money V; int32 Style; };
			const FBs Left[] = {{TEXT("Cash, bank and till"), CashV, 0}, {TEXT("Inventory"), Inv, 0}, {TEXT("Dues to collect"), Rec, 0}, {TEXT("Current assets"), Current, 1},
				{TEXT("Equipment, net"), Equip, 0}, {TEXT("Deposits"), Dep, 0}, {TEXT("Total assets"), Assets, 2}};
			const FBs Right[] = {{TEXT("Wages owed"), WagesOwed, 0}, {TEXT("Taxes owed"), TaxOwed, 0}, {TEXT("Current liabilities"), CurLiab, 1},
				{TEXT("Loans"), Loans, 0}, {TEXT("Total liabilities"), Liab, 1}, {TEXT("Owner money paid in"), PaidIn, 0}, {TEXT("Profit kept"), Retained, 0},
				{TEXT("Equity"), PaidIn + Retained, 2}};
			HeaderRow(G, {TEXT("Assets"), TEXT(""), TEXT("    "), TEXT("Liabilities and equity"), TEXT("")});
			for (int32 I = 0; I < 8; ++I)
			{
				if (I < 7)
				{
					Cell(G, 0, I + 1, Text(Left[I].Name, 11, Left[I].Style > 0, Left[I].Style > 0 ? FLinearColor::White : ColText));
					Cell(G, 1, I + 1, Text(M(Left[I].V), 11, Left[I].Style > 0));
				}
				Cell(G, 3, I + 1, Text(Right[I].Name, 11, Right[I].Style > 0, Right[I].Style > 0 ? FLinearColor::White : ColText));
				Cell(G, 4, I + 1, Text(M(Right[I].V), 11, Right[I].Style > 0, Right[I].V < 0 ? ColBad : ColText));
			}
			Add(Content, G, 8.f);
			TArray<TSharedRef<SWidget>> Ratios;
			Ratios.Add(Tile(TEXT("Current ratio"), CurLiab > 0 ? FString::Printf(TEXT("%.2f"), static_cast<double>(Current) / static_cast<double>(CurLiab)) : FString(TEXT("n/a")),
				TEXT("short-term assets per $ owed soon")));
			const gp::Money Eq = PaidIn + Retained;
			Ratios.Add(Tile(TEXT("Debt to equity"), Eq > 0 ? FString::Printf(TEXT("%.2f"), static_cast<double>(Loans) / static_cast<double>(Eq)) : FString(TEXT("negative equity")),
				TEXT("banks like it under 2"), GPStyle::Muted, Eq > 0 && Loans < Eq * 2 ? GPStyle::Text : GPStyle::Warn));
			Ratios.Add(Tile(TEXT("Return on equity, yearly"), Eq > 0 ? FString::Printf(TEXT("%.0f%%"), static_cast<double>(Now.net) * 12.0 / static_cast<double>(Eq) * 100.0) : FString(TEXT("-"))));
			Add(Content, TileRow(Ratios), 0.f);
		}
		else if (Id == TEXT("charts"))
		{
			Title = TEXT("Daily results");
			Hint = TEXT("last 30 days");
			TArray<float> Revenue;
			TArray<float> Profit;
			TArray<FString> Labels;
			const int32 N = static_cast<int32>(B->history.size());
			for (int32 I = FMath::Max(0, N - 30); I < N; ++I)
			{
				const gp::DayStats& St = B->history[static_cast<size_t>(I)];
				Revenue.Add(static_cast<float>(gp::toDollars(St.revenue)));
				Profit.Add(static_cast<float>(gp::toDollars(St.profit)));
				Labels.Add(FString::FromInt(gp::dayOfMonthOf(St.day)));
			}
			TSharedRef<SHorizontalBox> Charts = HBox();
			AddFill(Charts, SNew(SGrandPlanBarChart).Values(Revenue).Labels(Labels).Title(TEXT("Daily sales")).ValuePrefix(TEXT("$")).Height(170.f));
			AddFill(Charts, SNew(SGrandPlanBarChart).Values(Profit).Labels(Labels).Title(TEXT("Daily profit")).ValuePrefix(TEXT("$")).Height(170.f).Color(GPStyle::Good), 0.f);
			Add(Content, Charts, 0.f);
		}
		else if (Id == TEXT("ledger"))
		{
			Title = TEXT("Ledger");
			Hint = TEXT("latest entries");
			int32 Shown = 0;
			for (auto It = B->ledger.journal().rbegin(); It != B->ledger.journal().rend() && Shown < 30; ++It, ++Shown)
			{
				gp::Money CashMove = 0;
				for (const gp::JournalLine& Line : It->lines)
				{
					if (Line.account == gp::Account::Cash)
					{
						CashMove += Line.amount;
					}
				}
				TSharedRef<SHorizontalBox> LRow = HBox();
				LRow->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(90.f)[Text(S(gp::isoDay(It->day)), 10, false, ColDim)]];
				LRow->AddSlot().FillWidth(1.f)[Text(S(It->memo), 10)];
				LRow->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(110.f).HAlign(HAlign_Right)[Text(CashMove != 0 ? M(CashMove) : FString(), 10, false, CashMove >= 0 ? ColGood : ColText)]];
				Add(Content, LRow, 1.f);
			}
		}
		else
		{
			continue;
		}
		// Header: title, hint and move buttons.
		TSharedRef<SHorizontalBox> Head = HBox();
		const FString FinGlyph = IconForCaption(Title);
		Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))[Icon(FinGlyph.IsEmpty() ? FString(TEXT("ui_target")) : FinGlyph, 22.f, GPStyle::Accent)];
		Head->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[TextLabel(Title, 14, true, FLinearColor::White)];
		if (!Hint.IsEmpty())
		{
			Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))[TextLabel(Hint, 10, false, GPStyle::Faint)];
		}
		Head->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 4.f, 0.f))[Btn(TEXT("Up"), [Mover, Pi]() { Mover(Pi, -1); }, GPStyle::EButton::Ghost, Pi > 0)];
		Head->AddSlot().AutoWidth()[Btn(TEXT("Down"), [Mover, Pi]() { Mover(Pi, 1); }, GPStyle::EButton::Ghost, Pi + 1 < Order.Num())];
		TSharedRef<SVerticalBox> Card = Column();
		Add(Card, Head, 8.f);
		Add(Card, Content, 0.f);
		Add(Box, Panel(Card), 10.f);
	}
	Add(Box, Btn(TEXT("Reset the layout"), [this, DefaultOrder]() { Inputs.Add(TEXT("fin_order"), DefaultOrder); bNeedsRebuild = true; }, GPStyle::EButton::Ghost), 4.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Banking and personal finances
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildMoneyPanel()
{
	gp::World* W = Sim();
	const std::vector<gp::MoneyAccount> Accounts = W->moneyAccounts();
	TSharedRef<SVerticalBox> Box = Column();
	// Every account in one list: what you hold, what you owe, what you can still draw.
	for (const gp::MoneyAccount& A : Accounts)
	{
		const bool bCash = A.kind == "cash";
		TSharedRef<SHorizontalBox> RowBox = HBox();
		const FLinearColor KindColor = bCash ? GPStyle::Good : (A.kind == "line" ? GPStyle::Accent : (A.kind == "card" ? GPStyle::Warn : GPStyle::Bad));
		const FString KindName = bCash ? FString(TEXT("Cash")) : (A.kind == "line" ? FString(TEXT("Credit line")) : (A.kind == "card" ? FString(TEXT("Card")) : FString(TEXT("Loan"))));
		RowBox->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))[SNew(SBox).WidthOverride(96.f).HAlign(HAlign_Left)[Pill(KindName, KindColor)]];
		RowBox->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Text(S(A.name) + (A.frozen ? TEXT("  (FROZEN)") : TEXT("")), 11, bCash, A.frozen ? ColBad : ColText)];
		FString Main;
		FString Sub;
		if (bCash)
		{
			Main = M(A.balance);
			Sub = TEXT("in the account");
		}
		else
		{
			Main = M(A.balance) + TEXT(" owed");
			const FString DueText = A.minimumDue > 0 ? FString::Printf(TEXT(", %s due %s"), *M(A.minimumDue), *S(gp::isoDay(A.dueDay))) : FString();
			Sub = A.kind == "loan" ? FString::Printf(TEXT("%.1f%%%s"), A.rate * 100.0, *DueText)
				: FString::Printf(TEXT("%s left of %s, %.1f%%%s"), *MS(A.available), *MS(A.limit), A.rate * 100.0, *DueText);
		}
		RowBox->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(140.f).HAlign(HAlign_Right)[Text(Main, 12, true, bCash ? (A.balance >= 0 ? FLinearColor::White : ColBad) : (A.balance > 0 ? ColWarn : ColDim))]];
		RowBox->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(12.f, 0.f, 0.f, 0.f))[SNew(SBox).WidthOverride(260.f)[Text(Sub, 10, false, ColDim)]];
		Add(Box, RowBox, 5.f);
	}

	// Move money: from one account to another.
	TArray<int32> FromIdx;
	TArray<int32> ToIdx;
	for (int32 I = 0; I < static_cast<int32>(Accounts.size()); ++I)
	{
		const gp::MoneyAccount& A = Accounts[static_cast<size_t>(I)];
		if (A.kind == "cash" || (A.kind == "line" && A.available > 0 && !A.frozen))
		{
			FromIdx.Add(I);
		}
		if (A.kind == "cash" || A.balance > 0)
		{
			ToIdx.Add(I);
		}
	}
	auto Pick = [this](const TCHAR* Key, const TArray<int32>& Options) -> int32
	{
		const int32 Want = Inputs.Contains(Key) ? FCString::Atoi(*Inputs.FindRef(Key)) : -1;
		return Options.Contains(Want) ? Want : (Options.Num() > 0 ? Options[0] : -1);
	};
	const int32 From = Pick(TEXT("mv_from"), FromIdx);
	int32 To = Pick(TEXT("mv_to"), ToIdx);
	if (To == From && ToIdx.Num() > 1)
	{
		To = ToIdx[0] == From ? ToIdx[1] : ToIdx[0];
	}
	auto Cycle = [](const TArray<int32>& Options, int32 Current)
	{
		const int32 At = Options.Find(Current);
		return Options.Num() == 0 ? -1 : Options[(At + 1) % Options.Num()];
	};
	if (From >= 0 && To >= 0)
	{
		const gp::MoneyAccount& FA = Accounts[static_cast<size_t>(From)];
		const gp::MoneyAccount& TA = Accounts[static_cast<size_t>(To)];
		TSharedRef<SHorizontalBox> MoveRow = HBox();
		AddRow(MoveRow, Text(TEXT("Move"), 11, true), 6.f);
		AddRow(MoveRow, Text(TEXT("$"), 11, false, ColDim), 2.f);
		AddRow(MoveRow, Input(TEXT("mv_amount"), TEXT("1000"), 90.f), 8.f);
		AddRow(MoveRow, Text(TEXT("from"), 10, false, ColDim), 4.f);
		const int32 NextFrom = Cycle(FromIdx, From);
		AddRow(MoveRow, Btn(S(FA.name), [this, NextFrom]() { Inputs.Add(TEXT("mv_from"), FString::FromInt(NextFrom)); bNeedsRebuild = true; }, GPStyle::EButton::Secondary), 8.f);
		AddRow(MoveRow, Text(TEXT("to"), 10, false, ColDim), 4.f);
		const int32 NextTo = Cycle(ToIdx, To);
		AddRow(MoveRow, Btn((TA.kind == "cash" ? FString() : FString(TEXT("pay off "))) + S(TA.name), [this, NextTo]() { Inputs.Add(TEXT("mv_to"), FString::FromInt(NextTo)); bNeedsRebuild = true; },
			GPStyle::EButton::Secondary), 8.f);
		const gp::MoneyEnd FromEnd = FA.end;
		const gp::MoneyEnd ToEnd = TA.end;
		AddRow(MoveRow, PrimaryButton(TEXT("Move it ") + TimeCost("transfer_cash"), [this, FromEnd, ToEnd]()
		{
			Run(Sim()->moveMoney(FromEnd, ToEnd, gp::toCents(InputNumber(TEXT("mv_amount")))));
		}));
		Add(Box, MoveRow, 10.f);
	}
	Add(Box, HintPara(TEXT("Click the from and to buttons to switch accounts. Your personal account and starter line are yours; each business pays its own bills from its own account, "
		"and only if it runs short does it use its own credit line, then its own card. Anything you send to a business counts as your investment in it.")), 6.f);
	return Panel(Box, TEXT("Your money"), TEXT("every account, and where each dollar sits"));
}

TSharedRef<SWidget> SGrandPlanRoot::BuildAssetsPanel(const gp::Business& B)
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	const gp::Id BizId = B.id;
	const FString TypeId = S(D.types[static_cast<size_t>(B.type)].id);
	TSharedRef<SVerticalBox> Box = Column();

	// What the business owns or leases.
	if (B.assets.empty())
	{
		Add(Box, Text(TEXT("Nothing yet beyond the starting kit."), 11, false, ColDim), 4.f);
	}
	for (int32 Slot = 0; Slot < static_cast<int32>(B.assets.size()); ++Slot)
	{
		const gp::AssetState& A = B.assets[static_cast<size_t>(Slot)];
		const gp::AssetDef& Def = D.assets[static_cast<size_t>(A.def)];
		const bool bOut = A.outUntil >= W->today();
		TSharedRef<SHorizontalBox> Row = HBox();
		AddRow(Row, Icon(Def.kind == "vehicle" ? TEXT("moving") : TEXT("ui_gear"), 30.f, bOut ? GPStyle::Bad : GPStyle::Accent), 12.f);
		TSharedRef<SVerticalBox> NameCol = Column();
		Add(NameCol, Text(S(Def.name), 12, true, FLinearColor::White), 0.f);
		FString Status = A.leased ? FString::Printf(TEXT("Leased, %s a month until %s"), *M(A.leasePayment), *S(gp::isoDay(A.leaseEnd)))
			: FString::Printf(TEXT("%s, worth about %s"), A.used ? TEXT("Bought used") : TEXT("Bought new"), *MS(W->assetResale(B, A)));
		if (A.loan != gp::kNoId && !W->loans[static_cast<size_t>(A.loan)].closed)
		{
			Status += FString::Printf(TEXT(", %s left on the loan"), *MS(W->loans[static_cast<size_t>(A.loan)].balance));
		}
		Add(NameCol, Text(bOut ? FString::Printf(TEXT("Broken down, back %s"), *S(gp::isoDay(A.outUntil + 1))) : Status, 10, false, bOut ? ColBad : ColDim), 0.f);
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[NameCol];
		const float Cond = static_cast<float>(A.condition);
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("Condition %.0f%%"), A.condition * 100.0), 10, false, ColDim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))[SNew(SGrandPlanMeter).Width(110.f).Fraction(Cond)
				.Color(Cond >= 0.6f ? GPStyle::Good : (Cond >= 0.35f ? GPStyle::Warn : GPStyle::Bad))]
		];
		AddRow(Row, Btn(FString::Printf(TEXT("Service %s"), *MS(W->assetServiceCost(B, A))), [this, BizId, Slot]() { Run(Sim()->serviceAsset(BizId, Slot)); },
			GPStyle::EButton::Secondary, A.condition <= 0.9 || bOut), 6.f);
		AddRow(Row, Btn(A.leased ? FString(TEXT("Return")) : FString(TEXT("Sell")), [this, BizId, Slot]() { Run(Sim()->sellAsset(BizId, Slot)); }, GPStyle::EButton::Ghost), 0.f);
		Add(Box, Row, 6.f);
	}

	// The catalogue: what this kind of business can use.
	const std::vector<int> Options = W->assetsFor(B.type);
	if (!Options.empty())
	{
		const int32 Pick = Inputs.Contains(TEXT("asset_pick")) ? FCString::Atoi(*Inputs.FindRef(TEXT("asset_pick"))) : Options.front();
		const int32 Chosen = std::find(Options.begin(), Options.end(), Pick) != Options.end() ? Pick : Options.front();
		const bool bUsed = Inputs.FindRef(TEXT("asset_used")) == TEXT("1");
		// Equipment first (it is what most shops need), vehicles on their own line.
		Add(Box, Text(TEXT("Shop for more"), 12, true, FLinearColor::White), 10.f);
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const char* Kind = Pass == 0 ? "equipment" : "vehicle";
			TSharedRef<SWrapBox> Chips = SNew(SWrapBox).UseAllottedSize(true);
			int32 Count = 0;
			for (const int Opt : Options)
			{
				const gp::AssetDef& Od = D.assets[static_cast<size_t>(Opt)];
				if (Od.kind != Kind)
				{
					continue;
				}
				++Count;
				const int32 OptIdx = Opt;
				Chips->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(S(Od.name), [this, OptIdx]() { Inputs.Add(TEXT("asset_pick"), FString::FromInt(OptIdx)); bNeedsRebuild = true; },
					OptIdx == Chosen ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)];
			}
			if (Count > 0)
			{
				TSharedRef<SHorizontalBox> KindRow = HBox();
				AddRow(KindRow, SNew(SBox).WidthOverride(90.f)[Text(Pass == 0 ? TEXT("Equipment") : TEXT("Vehicles"), 10, true, ColDim)], 6.f);
				AddFill(KindRow, Chips);
				Add(Box, KindRow, 4.f);
			}
		}
		const gp::AssetDef& Def = D.assets[static_cast<size_t>(Chosen)];
		FString Does;
		if (Def.addsCapacityFor(Std(TypeId)))
		{
			Does = FString::Printf(TEXT("+%d crew%s or station%s: serve more customers at once (staff them too)"), Def.capacity, Def.capacity == 1 ? TEXT("") : TEXT("s"), Def.capacity == 1 ? TEXT("") : TEXT("s"));
		}
		if (Def.boostsDemandFor(Std(TypeId)))
		{
			Does += (Does.IsEmpty() ? FString() : FString(TEXT("; "))) + FString::Printf(TEXT("about +%.0f%% customers (delivery, call-outs)"), Def.demandBoost * 100.0);
		}
		TSharedRef<SHorizontalBox> Head = HBox();
		AddRow(Head, Text(Does, 11, false, GPStyle::Good), 12.f);
		AddRow(Head, Btn(TEXT("New"), [this]() { Inputs.Add(TEXT("asset_used"), TEXT("0")); bNeedsRebuild = true; }, bUsed ? GPStyle::EButton::Ghost : GPStyle::EButton::ChipActive), 4.f);
		AddRow(Head, Btn(TEXT("Used"), [this]() { Inputs.Add(TEXT("asset_used"), TEXT("1")); bNeedsRebuild = true; }, bUsed ? GPStyle::EButton::ChipActive : GPStyle::EButton::Ghost), 0.f);
		Add(Box, Head, 6.f);

		// Three ways to pay, side by side.
		TSharedRef<SHorizontalBox> Ways = HBox();
		const gp::AssetPay Pays[] = {gp::AssetPay::Cash, gp::AssetPay::Loan, gp::AssetPay::Lease};
		for (const gp::AssetPay Pay : Pays)
		{
			const gp::AssetQuote Q = W->quoteAsset(BizId, Chosen, bUsed, Pay);
			TSharedRef<SVerticalBox> Way = Column();
			const TCHAR* WayName = Pay == gp::AssetPay::Cash ? TEXT("Pay cash") : (Pay == gp::AssetPay::Loan ? TEXT("Finance it") : TEXT("Lease it"));
			Add(Way, Text(WayName, 12, true, FLinearColor::White), 0.f);
			if (Pay == gp::AssetPay::Cash)
			{
				Add(Way, Text(MS(gp::toCents(Q.price)), 18, true, FLinearColor::White), 2.f);
				Add(Way, Text(TEXT("yours outright"), 10, false, ColDim), 2.f);
			}
			else
			{
				Add(Way, Text(FString::Printf(TEXT("%s/mo"), *MS(gp::toCents(Q.payment))), 18, true, FLinearColor::White), 2.f);
				Add(Way, Text(Pay == gp::AssetPay::Loan ? FString::Printf(TEXT("%s down, %d months, %.1f%%"), *MS(gp::toCents(Q.down)), Q.months, Q.rate * 100.0)
					: FString::Printf(TEXT("%d months, then it goes back"), Q.months), 10, false, ColDim), 2.f);
				Add(Way, Text(FString::Printf(TEXT("%s over the term"), *MS(gp::toCents(Q.totalCost))), 10, false, ColDim), 0.f);
			}
			if (!Q.allowed)
			{
				Add(Way, Text(S(Q.why), 10, false, ColWarn), 2.f);
			}
			Add(Way, PrimaryButton(TEXT("Go ") + TimeCost("buy_asset", bUseAssistant), [this, BizId, Chosen, bUsed, Pay]()
			{
				Run(Sim()->buyAsset(BizId, Chosen, bUsed, Pay, bUseAssistant));
			}, Q.allowed), 6.f);
			Ways->AddSlot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 10.f, 0.f))[Panel(Way)];
		}
		Add(Box, Ways, 6.f);
		const gp::AssetQuote Run1 = W->quoteAsset(BizId, Chosen, bUsed, gp::AssetPay::Cash);
		Add(Box, HintPara(FString::Printf(TEXT("Running costs about %s a month (fuel or power, insurance, upkeep). "), *MS(gp::toCents(Run1.runningMonthly))) +
			(bUsed ? TEXT("Used units cost less but arrive worn, wear faster and break down more often.") : TEXT("New units break down rarely at first; wear raises the odds over the years."))), 4.f);
	}
	return Panel(Box, TEXT("Equipment and vehicles"));
}

TSharedRef<SWidget> SGrandPlanRoot::BuildSpotReport(int32 Type, gp::Id Space, bool bCompact)
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	const gp::Space& Sp = W->spaces[static_cast<size_t>(Space)];
	const gp::SpotReport Rep = W->spotReport(Type, Space);
	TSharedRef<SVerticalBox> Box = Column();

	TSharedRef<SHorizontalBox> Top = HBox();
	Top->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Text(S(D.districts[static_cast<size_t>(Sp.district)].name), 13, true, FLinearColor::White)];
	const FLinearColor ConfColor = Rep.studyLevel == 0 ? GPStyle::Warn : (Rep.studyLevel == 1 ? GPStyle::Accent : GPStyle::Good);
	Top->AddSlot().AutoWidth().VAlign(VAlign_Center)[Pill(S(Rep.confidence), ConfColor)];
	Add(Box, Top, 2.f);

	// Sales as a range: the bar's width is the uncertainty.
	Add(Box, Caption(TEXT("Expected sales once known")), 4.f);
	Add(Box, Text(FString::Printf(TEXT("%s - %s /day"), *MS(gp::toCents(Rep.salesLow)), *MS(gp::toCents(Rep.salesHigh))), 15, true, FLinearColor::White), 0.f);
	{
		const double Span = FMath::Max(1.0, Rep.salesHigh * 1.25);
		const float L = static_cast<float>(Rep.salesLow / Span);
		const float Hh = static_cast<float>(Rep.salesHigh / Span);
		Add(Box, SNew(SGrandPlanRangeBar).Lo(L).Hi(Hh).Width(bCompact ? 200.f : 260.f).Color(ConfColor), 2.f);
	}
	Add(Box, Text(FString::Printf(TEXT("First months: about %s/day while people find you"), *MS(gp::toCents(Rep.salesMid * Rep.month1Share))), 10, false, ColDim), 4.f);

	// Rent burden.
	const double BurdenHi = Rep.rentShareHigh;
	const FLinearColor RentColor = BurdenHi <= 0.12 ? ColGood : (BurdenHi <= 0.2 ? ColWarn : ColBad);
	TSharedRef<SHorizontalBox> RentRow = HBox();
	AddRow(RentRow, Icon(TEXT("ui_bank"), 18.f, GPStyle::Muted), 6.f);
	AddRow(RentRow, Text(FString::Printf(TEXT("%s/mo rent, %.0f-%.0f%% of sales"), *MS(Rep.rentMonthly), Rep.rentShareLow * 100.0, Rep.rentShareHigh * 100.0), 10, false, RentColor), 0.f);
	Add(Box, RentRow, 2.f);

	TSharedRef<SHorizontalBox> RivalRow = HBox();
	AddRow(RivalRow, Icon(TEXT("ui_target"), 18.f, GPStyle::Muted), 6.f);
	AddRow(RivalRow, Text(FString::Printf(TEXT("%d rival%s here, %d within 3 km"), Rep.rivalsSameDistrict, Rep.rivalsSameDistrict == 1 ? TEXT("") : TEXT("s"), Rep.rivalsNearby), 10, false,
		Rep.rivalsSameDistrict == 0 ? ColGood : (Rep.rivalsSameDistrict >= 3 ? ColBad : ColText)), 0.f);
	Add(Box, RivalRow, 2.f);

	TSharedRef<SHorizontalBox> CrowdRow = HBox();
	AddRow(CrowdRow, Icon(TEXT("ui_people"), 18.f, GPStyle::Muted), 6.f);
	const TCHAR* Traffic = Rep.trafficLevel == 2 ? TEXT("Busy") : (Rep.trafficLevel == 0 ? TEXT("Quiet") : TEXT("Average"));
	AddRow(CrowdRow, Text(FString::Printf(TEXT("%s street, crowd fit %s"), Traffic, Rep.fit >= 1.1 ? TEXT("strong") : (Rep.fit <= 0.9 ? TEXT("weak") : TEXT("average"))), 10, false,
		Rep.fit >= 1.1 ? ColGood : (Rep.fit <= 0.9 ? ColWarn : ColText)), 0.f);
	Add(Box, CrowdRow, 2.f);

	Add(Box, SNew(SBox).HeightOverride(22.f).VAlign(VAlign_Center)
		[
			Rep.equipmentReady ? Pill(TEXT("Equipment ready"), GPStyle::Good) : StaticCastSharedRef<SWidget>(SNew(SSpacer))
		], 2.f);

	if (!bCompact)
	{
		if (!Rep.siteNote.empty())
		{
			Add(Box, Text(S(Rep.siteNote), 10, false, ColText), 2.f);
		}
		Add(Box, Text(FString::Printf(TEXT("Likes it most here: %s"), *S(Rep.bestCrowd)), 10, false, ColDim), 2.f);
		FString Unknowns;
		for (const std::string& U : Rep.unknowns)
		{
			Unknowns += TEXT("- ") + S(U) + TEXT("\n");
		}
		Add(Box, HintPara(TEXT("Still unknown. ") + Unknowns), 4.f);
	}
	else
	{
		FString Unknowns;
		for (const std::string& U : Rep.unknowns)
		{
			Unknowns += S(U) + TEXT(". ");
		}
		Add(Box, HintPara(FString::Printf(TEXT("%d things nobody can promise. "), static_cast<int32>(Rep.unknowns.size())) + Unknowns), 2.f);
	}

	// Research and action.
	const int32 TypeIdx = Type;
	const gp::Id SpaceId = Space;
	const int32 SpotDistrict = Sp.district;
	TSharedRef<SWrapBox> Acts = SNew(SWrapBox).UseAllottedSize(true);
	Acts->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(TEXT("Open here"), [this, SpaceId, SpotDistrict, TypeIdx]()
	{
		PlanType = TypeIdx;
		PlanDistrict = SpotDistrict;
		PlanSpace = SpaceId;
		SelectedBusiness = -2;
		Screen = EGrandPlanScreen::Business;
		bNeedsRebuild = true;
	}, GPStyle::EButton::Primary)];
	if (Rep.studyLevel < 1)
	{
		Acts->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(TEXT("Walk the block ") + TimeCost("walk_spot", bUseAssistant),
			[this, TypeIdx, SpaceId]() { Run(Sim()->studySpot(TypeIdx, SpaceId, 1, bUseAssistant)); }, GPStyle::EButton::Secondary)];
	}
	if (Rep.studyLevel < 2)
	{
		Acts->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(TEXT("Market study $1.5k"),
			[this, TypeIdx, SpaceId]() { Run(Sim()->studySpot(TypeIdx, SpaceId, 2, bUseAssistant)); }, GPStyle::EButton::Secondary)];
	}
	if (bCompact && Sp.lot >= 0)
	{
		const int32 SpotLot = static_cast<int32>(Sp.lot);
		Acts->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(TEXT("Show"), [this, SpotLot]() { Inputs.Add(TEXT("city_lot"), FString::FromInt(SpotLot)); bNeedsRebuild = true; },
			GPStyle::EButton::Ghost)];
	}
	Add(Box, Acts, 4.f);
	return Box;
}

TSharedRef<SWidget> SGrandPlanRoot::BuildBanking()
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Banking and money"), TEXT("Loans, credit lines, and moving money between you and your businesses.")), 4.f);

	TArray<TSharedRef<SWidget>> Tiles;
	Tiles.Add(Tile(TEXT("Personal cash"), M(W->personalCash()), FString(), GPStyle::Muted, W->personalCash() < 0 ? GPStyle::Bad : FLinearColor::White));
	Tiles.Add(Tile(TEXT("Starter line available"), MS(W->creditAvailable(W->player.creditLine)), TEXT("$75,000 over 120 months, no requirements")));
	Tiles.Add(Tile(TEXT("Credit score"), FString::FromInt(W->player.creditScore), W->player.creditScore >= 700 ? FString(TEXT("good")) : FString(TEXT("fair")),
		W->player.creditScore >= 700 ? GPStyle::Good : GPStyle::Muted));
	Tiles.Add(Tile(TEXT("Prime rate"), Pct1(W->macro.primeRate), TEXT("loans are priced off it")));
	Add(Box, TileRow(Tiles), 12.f);
	Add(Box, BuildMoneyPanel(), 10.f);

	// Apply
	const std::vector<gp::Id> Owned = W->playerBusinesses();
	TSharedRef<SVerticalBox> Apply = Column();
	const int32 Bank = FMath::Clamp(static_cast<int32>(InputNumber(TEXT("bank"))), 0, static_cast<int32>(D.banks.size()) - 1);
	gp::Id Borrower = static_cast<gp::Id>(Inputs.Contains(TEXT("borrower")) ? InputNumber(TEXT("borrower")) : (Owned.empty() ? -1 : Owned.front()));
	const bool bLine = InputValue(TEXT("line")) == TEXT("1");

	TSharedRef<SGridPanel> Form = SNew(SGridPanel);
	auto FormRow = [&Form](int32 Index, const FString& Name, const TSharedRef<SWidget>& Content)
	{
		Form->AddSlot(0, Index).Padding(FMargin(0.f, 6.f, 16.f, 6.f)).VAlign(VAlign_Center)[TextLabel(Name, 10, true, GPStyle::Muted)];
		Form->AddSlot(1, Index).Padding(FMargin(0.f, 6.f)).VAlign(VAlign_Center)[Content];
	};

	TSharedRef<SWrapBox> Banks = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 Bi = 0; Bi < static_cast<int32>(D.banks.size()); ++Bi)
	{
		const gp::BankDef& BD = D.banks[static_cast<size_t>(Bi)];
		const double Trust = Bi < static_cast<int32>(W->player.bankTrust.size()) ? W->player.bankTrust[static_cast<size_t>(Bi)] : 0.0;
		const FString Note = FString::Printf(TEXT("score %d+, %.0f%% down, tier %c max, trust %.0f/%.0f"), BD.minScore, BD.minDown * 100.0, BD.maxTier, Trust, BD.minTrust);
		Banks->AddSlot().Padding(FMargin(0.f, 0.f, 8.f, 6.f))
		[
			Btn(S(BD.name) + TEXT("  -  ") + Note, [this, Bi]() { Inputs.Add(TEXT("bank"), FString::FromInt(Bi)); bNeedsRebuild = true; },
				Bi == Bank ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)
		];
	}
	FormRow(0, TEXT("Bank"), Banks);

	TSharedRef<SWrapBox> Who = SNew(SWrapBox).UseAllottedSize(true);
	Who->AddSlot().Padding(FMargin(0.f, 0.f, 8.f, 6.f))
	[
		Btn(TEXT("You personally"), [this]() { Inputs.Add(TEXT("borrower"), TEXT("-1")); bNeedsRebuild = true; },
			Borrower == gp::kNoId ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)
	];
	for (const gp::Id Bid : Owned)
	{
		Who->AddSlot().Padding(FMargin(0.f, 0.f, 8.f, 6.f))
		[
			Btn(S(W->businesses[static_cast<size_t>(Bid)].name), [this, Bid]() { Inputs.Add(TEXT("borrower"), FString::FromInt(Bid)); bNeedsRebuild = true; },
				Bid == Borrower ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)
		];
	}
	FormRow(1, TEXT("Borrower"), Who);

	TSharedRef<SHorizontalBox> Kind = HBox();
	AddRow(Kind, Btn(TEXT("Term loan"), [this]() { Inputs.Add(TEXT("line"), TEXT("0")); bNeedsRebuild = true; }, bLine ? GPStyle::EButton::Chip : GPStyle::EButton::ChipActive), 6.f);
	AddRow(Kind, Btn(TEXT("Credit line"), [this]() { Inputs.Add(TEXT("line"), TEXT("1")); bNeedsRebuild = true; }, bLine ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip));
	FormRow(2, TEXT("Kind"), Kind);

	TSharedRef<SHorizontalBox> AmountRow = HBox();
	AddRow(AmountRow, Text(TEXT("$"), 11, false, ColDim), 4.f);
	// Suggest what the borrower actually needs: a plan's gap to launch plus a month of cushion.
	FString SuggestAmount = TEXT("10000");
	if (const gp::Business* Need = Borrower == gp::kNoId ? nullptr : W->findBusiness(Borrower))
	{
		if (Need->state == gp::BizState::Planning)
		{
			const gp::LaunchCost Lc = W->launchCost(Need->type, Need->space, Need->kitTier, Need);
			const double Gap = gp::toDollars(Lc.total() - Need->ledger.cash()) * 1.15;
			SuggestAmount = FString::FromInt(FMath::Max(1000, static_cast<int32>(FMath::RoundToDouble(Gap / 1000.0) * 1000.0)));
		}
	}
	AddRow(AmountRow, Input(TEXT("amount"), SuggestAmount, 110.f), 16.f);
	if (!bLine)
	{
		AddRow(AmountRow, Text(TEXT("over"), 11, false, ColDim), 6.f);
		AddRow(AmountRow, Input(TEXT("term"), TEXT("84"), 50.f), 4.f);
		AddRow(AmountRow, Text(TEXT("months"), 11, false, ColDim), 16.f);
	}
	AddRow(AmountRow, Btn(TEXT("Update quote"), [this]() { bNeedsRebuild = true; }, GPStyle::EButton::Ghost));
	FormRow(3, TEXT("Amount"), AmountRow);
	Add(Apply, Form, 0.f);

	const gp::Business* BorrowerBiz = W->findBusiness(Borrower);
	const int32 RiskType = BorrowerBiz ? BorrowerBiz->type : 0;
	const gp::Money Amount = gp::toCents(InputNumber(TEXT("amount")));
	const gp::LoanQuote Q = W->quoteLoan(Bank, Borrower, Amount, static_cast<int>(InputNumber(TEXT("term"))), bLine, RiskType);
	const bool bQuick = W->quickDecision(Bank, Amount, bLine);
	const gp::Day Cooldown = -1;
	TArray<TSharedRef<SWidget>> QuoteTiles;
	int32 Met = 0;
	for (const gp::LoanCheck& C : Q.checks)
	{
		Met += C.pass ? 1 : 0;
	}
	QuoteTiles.Add(Tile(TEXT("Requirements"), FString::Printf(TEXT("%d of %d met"), Met, static_cast<int32>(Q.checks.size())),
		Q.approved ? FString(TEXT("you will be approved")) : FString(TEXT("see the list below")), Q.approved ? GPStyle::Good : GPStyle::Warn,
		Q.approved ? GPStyle::Good : GPStyle::Bad));
	QuoteTiles.Add(Tile(TEXT("Rate"), FString::Printf(TEXT("%.2f%%"), Q.rate * 100.0), bLine ? FString(TEXT("floats with prime")) : FString(TEXT("fixed"))));
	QuoteTiles.Add(Tile(TEXT("Monthly payment"), bLine ? FString(TEXT("interest only")) : M(Q.monthlyPayment)));
	QuoteTiles.Add(Tile(TEXT("Decision"), bQuick ? FString(TEXT("On the spot")) : FString(TEXT("Tonight")),
		bQuick ? FString(TEXT("a loan officer decides now")) : FString(TEXT("credit committee at midnight")), GPStyle::Muted, bQuick ? GPStyle::Good : GPStyle::Text));
	Add(Apply, TileRow(QuoteTiles), 12.f);
	// The bank's checklist: no odds, just what it needs and where you stand.
	TSharedRef<SGridPanel> Checks = SNew(SGridPanel).FillColumn(2, 1.f);
	int32 CheckRow = 0;
	for (const gp::LoanCheck& C : Q.checks)
	{
		Checks->AddSlot(0, CheckRow).Padding(FMargin(0.f, 3.f, 10.f, 3.f))[Pill(C.pass ? TEXT("OK") : TEXT("NO"), C.pass ? GPStyle::Good : GPStyle::Bad)];
		Checks->AddSlot(1, CheckRow).Padding(FMargin(0.f, 3.f, 14.f, 3.f)).VAlign(VAlign_Center)[TextLabel(S(C.name), 10, true)];
		Checks->AddSlot(2, CheckRow).Padding(FMargin(0.f, 3.f)).VAlign(VAlign_Center)[TextLabel(S(C.detail), 10, false, GPStyle::Muted)];
		++CheckRow;
	}
	Add(Apply, Checks, 10.f);
	Add(Apply, HintPara(TEXT("Each application is a hard inquiry (-2 score). Loans to a business need your personal guarantee. Your own stake counts your cash plus what is left on your starter line.")), 8.f);
	Add(Apply, PrimaryButton(bQuick ? TEXT("Apply and get an answer now") : TEXT("Send the application"), [this, Bank, Borrower, bLine, RiskType]()
	{
		Run(Sim()->applyForLoan(Bank, Borrower, gp::toCents(InputNumber(TEXT("amount"))), static_cast<int>(InputNumber(TEXT("term"))), bLine, RiskType));
	}, Cooldown < 0), 8.f);
	for (const gp::LoanApplication& A : W->applications)
	{
		Add(Apply, Text(FString::Printf(TEXT("Pending: %s at %s, decided tonight."), *MS(A.amount), *S(D.banks[static_cast<size_t>(A.bank)].name)), 10, false, ColWarn));
	}
	Add(Box, Panel(Apply, TEXT("Apply for financing"), TimeCost("apply_loan", bUseAssistant)), 10.f);

	// Cards and the starter line
	{
		TSharedRef<SVerticalBox> Cards = Column();
		TSharedRef<SHorizontalBox> CardRow = HBox();
		AddRow(CardRow, Btn(TEXT("Personal credit card"), [this, Bank]() { Run(Sim()->applyForCard(Bank, gp::kNoId)); }, GPStyle::EButton::Secondary,
			W->player.creditCard == gp::kNoId));
		for (const gp::Id Bid : Owned)
		{
			const gp::Business& Ob = W->businesses[static_cast<size_t>(Bid)];
			AddRow(CardRow, Btn(TEXT("Business card: ") + S(Ob.name), [this, Bank, Bid]() { Run(Sim()->applyForCard(Bank, Bid)); }, GPStyle::EButton::Secondary,
				Ob.creditCard == gp::kNoId));
		}
		Add(Cards, CardRow, 0.f);
		Add(Cards, HintPara(TEXT("Cards (from the bank selected above) need a 600+ score; the limit grows with your score. They pay bills when cash runs short, give 1% back, "
			"charge 22.99% and want at least 3% each month. Miss a minimum: reminder, final notice, then collections and a frozen account.")), 6.f);
		Add(Box, Panel(Cards, TEXT("Credit cards"), TimeCost("apply_loan") + TEXT(" per card")), 10.f);
	}

	return Box;
}

// ---------------------------------------------------------------------------------------
// Marketing
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildMarketing()
{
	gp::World* W = Sim();
	gp::Business* B = Selected();
	if (!B)
	{
		return BuildNoBusiness();
	}
	const gp::GameData& D = W->data;
	const gp::Id Id = B->id;
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, BuildBusinessPicker());
	Add(Box, Heading(TEXT("Marketing"), S(B->name)), 4.f);

	Add(Box, BuildDemographicsPanel(*B), 10.f);

	const gp::BusinessTypeDef& MType = D.types[static_cast<size_t>(B->type)];
	Add(Box, HintPara(FString::Printf(TEXT("Your customers: %.0f%% aged 18-34, %.0f%% 35-54, %.0f%% 55+; %.0f%% men, %.0f%% women. Ads that reach other people work less."),
		MType.audAge[0] * 100.0, MType.audAge[1] * 100.0, MType.audAge[2] * 100.0, MType.audGender[0] * 100.0, MType.audGender[1] * 100.0)), 6.f);

	// Advertising: pick a kind of media, then the outlet, then the audience.
	{
		TSharedRef<SVerticalBox> Ads = Column();
		struct FKind { const TCHAR* Id; const TCHAR* Label; };
		static const FKind Kinds[] = {{TEXT("social"), TEXT("Social media")}, {TEXT("search"), TEXT("Search")}, {TEXT("local"), TEXT("Flyers")}, {TEXT("print"), TEXT("Newspaper and magazines")},
			{TEXT("radio"), TEXT("Radio")}, {TEXT("tv"), TEXT("TV")}, {TEXT("outdoor"), TEXT("Billboards and transit")}};
		if (!Inputs.Contains(TEXT("mk_kind")))
		{
			Inputs.Add(TEXT("mk_kind"), TEXT("social"));
		}
		const FString Kind = Inputs.FindRef(TEXT("mk_kind"));
		TSharedRef<SWrapBox> KindRow = SNew(SWrapBox).UseAllottedSize(true);
		for (const FKind& K : Kinds)
		{
			const FString KId = K.Id;
			KindRow->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(K.Label, [this, KId]() { Inputs.Add(TEXT("mk_kind"), KId); Inputs.Remove(TEXT("mk_ch")); bNeedsRebuild = true; },
				Kind == KId ? GPStyle::EButton::Primary : GPStyle::EButton::Ghost)];
		}
		Add(Ads, KindRow, 4.f);
		// Outlets of that kind.
		int32 Chosen = Inputs.Contains(TEXT("mk_ch")) ? FCString::Atoi(*Inputs.FindRef(TEXT("mk_ch"))) : -1;
		TSharedRef<SWrapBox> Outlets = SNew(SWrapBox).UseAllottedSize(true);
		for (int32 Ci = 0; Ci < static_cast<int32>(D.adChannels.size()); ++Ci)
		{
			const gp::AdChannelDef& Ch = D.adChannels[static_cast<size_t>(Ci)];
			if (S(Ch.kind) != Kind)
			{
				continue;
			}
			if (Chosen < 0 || S(D.adChannels[static_cast<size_t>(Chosen)].kind) != Kind)
			{
				Chosen = Ci;
			}
			Outlets->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(FString::Printf(TEXT("%s  (from %s/day)"), *S(Ch.name), *MS(gp::toCents(Ch.minPerDay))),
				[this, Ci]() { Inputs.Add(TEXT("mk_ch"), FString::FromInt(Ci)); bNeedsRebuild = true; }, GPStyle::EButton::Secondary)];
		}
		Add(Ads, Outlets, 8.f);
		if (Chosen >= 0)
		{
			const gp::AdChannelDef& Ch = D.adChannels[static_cast<size_t>(Chosen)];
			const int32 Ci = Chosen;
			auto Mask = [this](const TCHAR* Key, int32 Default) { return Inputs.Contains(Key) ? FCString::Atoi(*Inputs.FindRef(Key)) : Default; };
			const int32 SegMask = Ch.targetable ? Mask(TEXT("mk_seg"), 0x1F) : 0xFF;
			const int32 AgeMask = Ch.targetable ? Mask(TEXT("mk_age"), 7) : 7;
			const int32 GenMask = Ch.targetable ? Mask(TEXT("mk_gen"), 3) : 3;
			Add(Ads, Text(S(Ch.name), 13, true, FLinearColor::White), 2.f);
			Add(Ads, HintPara(Ch.targetable ? FString(TEXT("You choose who sees it. A narrow audience gets more for the money, if it is the right one."))
				: FString(TEXT("This outlet's audience is fixed: the focus below shows who it reaches."))), 6.f);
			// Focus chips: clickable when targetable, greyed and preset otherwise.
			auto ChipRow = [&](const TCHAR* Label, int32 Count, TFunction<FString(int32)> Name, TFunction<bool(int32)> On, const TCHAR* Key, int32 Current)
			{
				TSharedRef<SHorizontalBox> RowBox = HBox();
				AddRow(RowBox, SNew(SBox).WidthOverride(90.f)[Text(Label, 10, false, ColDim)], 4.f);
				for (int32 I = 0; I < Count; ++I)
				{
					const FString KeyStr = Key;
					AddRow(RowBox, Btn(Name(I), [this, KeyStr, Current, I]() { Inputs.Add(KeyStr, FString::FromInt(Current ^ (1 << I))); bNeedsRebuild = true; },
						On(I) ? GPStyle::EButton::Primary : GPStyle::EButton::Ghost, Ch.targetable), 4.f);
				}
				Add(Ads, RowBox, 4.f);
			};
			ChipRow(TEXT("Groups"), static_cast<int32>(D.segments.size()), [&D](int32 I) { return S(D.segments[static_cast<size_t>(I)].name); },
				[&](int32 I) { return Ch.targetable ? ((SegMask >> I) & 1) != 0 : Ch.segmentAffinity[static_cast<size_t>(I)] >= 0.6; }, TEXT("mk_seg"), SegMask);
			static const TCHAR* AgeNames[] = {TEXT("18-34"), TEXT("35-54"), TEXT("55+")};
			ChipRow(TEXT("Ages"), 3, [](int32 I) { return FString(AgeNames[I]); },
				[&](int32 I) { return Ch.targetable ? ((AgeMask >> I) & 1) != 0 : Ch.age[static_cast<size_t>(I)] >= 0.35; }, TEXT("mk_age"), AgeMask);
			static const TCHAR* GenNames[] = {TEXT("Men"), TEXT("Women")};
			ChipRow(TEXT("Gender"), 2, [](int32 I) { return FString(GenNames[I]); },
				[&](int32 I) { return Ch.targetable ? ((GenMask >> I) & 1) != 0 : Ch.gender[static_cast<size_t>(I)] >= 0.55; }, TEXT("mk_gen"), GenMask);
			const gp::AdReach Reach = W->adReach(*B, Ci, static_cast<std::uint8_t>(SegMask), static_cast<std::uint8_t>(AgeMask), static_cast<std::uint8_t>(GenMask));
			double Avg = 0;
			for (size_t Si = 0; Si < D.segments.size(); ++Si)
			{
				Avg += Reach.perHundred[Si] / static_cast<double>(D.segments.size());
			}
			TArray<TSharedRef<SWidget>> ReachTiles;
			ReachTiles.Add(Tile(TEXT("Audience match"), FString::Printf(TEXT("%.0f%%"), Reach.fit * 100.0), TEXT("with your customers"), GPStyle::Muted,
				Reach.fit >= 1.1 ? GPStyle::Good : (Reach.fit >= 0.8 ? GPStyle::Text : GPStyle::Bad)));
			ReachTiles.Add(Tile(TEXT("Focus"), FString::Printf(TEXT("x%.2f"), Reach.concentration), Ch.targetable ? FString(TEXT("narrower = stronger")) : FString(TEXT("fixed audience"))));
			ReachTiles.Add(Tile(TEXT("Awareness per $100"), FString::Printf(TEXT("+%.2f pts"), Avg * 100.0), TEXT("average over all groups")));
			Add(Ads, TileRow(ReachTiles), 8.f);
			const FString SpendKey = FString::Printf(TEXT("ad_spend_%d"), Ci);
			const FString DaysKey = FString::Printf(TEXT("ad_days_%d"), Ci);
			TSharedRef<SHorizontalBox> Launch = HBox();
			AddRow(Launch, Text(TEXT("$ a day"), 10, false, ColDim), 4.f);
			AddRow(Launch, Input(SpendKey, Num(Ch.minPerDay), 70.f));
			AddRow(Launch, Text(TEXT("for days"), 10, false, ColDim), 4.f);
			AddRow(Launch, Input(DaysKey, TEXT("14"), 40.f));
			AddRow(Launch, PrimaryButton(TEXT("Book the campaign"), [this, Id, Ci, SpendKey, DaysKey, SegMask, AgeMask, GenMask]()
			{
				Run(Sim()->startAdCampaign(Id, Ci, InputNumber(SpendKey), static_cast<int>(InputNumber(DaysKey)), bUseAssistant,
					static_cast<std::uint8_t>(SegMask), static_cast<std::uint8_t>(AgeMask), static_cast<std::uint8_t>(GenMask)));
			}));
			Add(Ads, Launch, 6.f);
		}
		for (const gp::AdCampaign& Ad : B->ads)
		{
			const gp::AdReach R = W->adReach(*B, Ad.channel, Ad.segMask, Ad.ageMask, Ad.genderMask);
			Add(Ads, Text(FString::Printf(TEXT("Running: %s, %s a day until %s (match %.0f%%)"), *S(D.adChannels[static_cast<size_t>(Ad.channel)].name), *MS(Ad.perDay),
				*S(gp::formatDay(Ad.endDay)), R.fit * 100.0), 10, false, ColGood));
		}
		Add(Box, Panel(Ads, TEXT("Advertising"), TimeCost("ad_campaign", bUseAssistant) + TEXT("; awareness fades without it")), 10.f);
	}

	// Signs, displays and accessibility: built once, they wear and keep working.
	{
		TSharedRef<SVerticalBox> Build = Column();
		struct FFixKind { const char* Id; const TCHAR* Label; };
		static const FFixKind FixKinds[] = {{"road_sign", TEXT("Road sign")}, {"storefront", TEXT("Storefront")}, {"window", TEXT("Window display")}, {"access", TEXT("Accessibility")}};
		for (const FFixKind& FK : FixKinds)
		{
			TSharedRef<SHorizontalBox> RowBox = HBox();
			AddRow(RowBox, SNew(SBox).WidthOverride(120.f)[Text(FK.Label, 11, true)], 6.f);
			int32 HaveSlot = -1;
			for (int32 Fs = 0; Fs < static_cast<int32>(B->fixtures.size()); ++Fs)
			{
				if (D.fixtures[static_cast<size_t>(B->fixtures[static_cast<size_t>(Fs)].fixture)].kind == FK.Id)
				{
					HaveSlot = Fs;
				}
			}
			if (HaveSlot >= 0)
			{
				const gp::FixtureState& FS = B->fixtures[static_cast<size_t>(HaveSlot)];
				const gp::FixtureDef& FD = D.fixtures[static_cast<size_t>(FS.fixture)];
				AddRow(RowBox, SNew(SBox).WidthOverride(300.f)[Text(FString::Printf(TEXT("%s, %.0f%% condition"), *S(FD.name), FS.condition * 100.0), 10, false,
					FS.condition < 0.5 ? ColBad : ColText)], 6.f);
				AddRow(RowBox, Btn(FString::Printf(TEXT("Repair %s"), *MS(gp::toCents(FD.cost * 0.4 * (1.0 - FS.condition)))), [this, Id, HaveSlot]() { Run(Sim()->repairFixture(Id, HaveSlot)); },
					GPStyle::EButton::Ghost, FS.condition <= 0.9), 10.f);
			}
			else
			{
				AddRow(RowBox, SNew(SBox).WidthOverride(300.f)[Text(TEXT("none"), 10, false, ColDim)], 6.f);
			}
			// The tiers wrap onto a second line rather than running off the panel.
			TSharedRef<SWrapBox> Tiers = SNew(SWrapBox).UseAllottedSize(true);
			for (int32 F = 0; F < static_cast<int32>(D.fixtures.size()); ++F)
			{
				const gp::FixtureDef& FD = D.fixtures[static_cast<size_t>(F)];
				if (FD.kind != FK.Id)
				{
					continue;
				}
				const FString Effect = FD.demand > 0 && FD.awareness > 0 ? FString(TEXT("helps people notice and choose you"))
					: (FD.demand > 0 ? FString(TEXT("helps some customers")) : FString(TEXT("helps people notice you")));
				Tiers->AddSlot().Padding(FMargin(0.f, 2.f, 4.f, 2.f))
				[
					Btn(FString::Printf(TEXT("Tier %d %s: %s"), FD.tier, *MS(gp::toCents(FD.cost)), *Effect), [this, Id, F]() { Run(Sim()->buildFixture(Id, F, bUseAssistant)); },
						GPStyle::EButton::Secondary)
				];
			}
			RowBox->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Tiers];
			Add(Build, RowBox, 6.f);
		}
		Add(Build, HintPara(TEXT("Road signs and storefronts keep people aware of you; displays and accessibility bring in people who would walk past. "
			"Everything fades with weather and use: repair it or it stops working.")), 4.f);
		Add(Box, Panel(Build, TEXT("Signs, displays and accessibility"), TimeCost("build_fixture", bUseAssistant) + TEXT(" to order one")), 10.f);
	}

	// Upkeep
	{
		TSharedRef<SVerticalBox> Upkeep = Column();
		TArray<TSharedRef<SWidget>> UpTiles;
		UpTiles.Add(Tile(TEXT("Equipment and decor"), FString::Printf(TEXT("%.0f%%"), B->kitCondition * 100.0), TEXT("condition"), GPStyle::Muted,
			B->kitCondition >= 0.7 ? GPStyle::Good : (B->kitCondition >= 0.45 ? GPStyle::Warn : GPStyle::Bad)));
		UpTiles.Add(Tile(TEXT("Store quality"), FString::Printf(TEXT("%.0f"), W->storeQuality(*B) * 100.0), TEXT("wear drags it down")));
		UpTiles.Add(Tile(TEXT("Last renovation"), B->renovatedDay > -1000 ? S(gp::isoDay(B->renovatedDay)) : FString(TEXT("never"))));
		Add(Upkeep, TileRow(UpTiles), 8.f);
		TSharedRef<SHorizontalBox> UpRow = HBox();
		AddRow(UpRow, Button(FString::Printf(TEXT("Repairs, %s (+35%%) "), *MS(W->repairCost(*B, false))) + TimeCost("renovate", bUseAssistant),
			[this, Id]() { Run(Sim()->renovate(Id, false, bUseAssistant)); }, B->kitCondition <= 0.9));
		AddRow(UpRow, Button(FString::Printf(TEXT("Full renovation, %s (like new) "), *MS(W->repairCost(*B, true))) + TimeCost("renovate", bUseAssistant),
			[this, Id]() { Run(Sim()->renovate(Id, true, bUseAssistant)); }));
		Add(Upkeep, UpRow, 4.f);
		Add(Box, Panel(Upkeep, TEXT("Upkeep and renovation"), TEXT("busy places wear faster")), 10.f);
	}

	TSharedRef<SVerticalBox> Reviews = Column();
	int32 Shown = 0;
	for (auto It = B->reviews.rbegin(); It != B->reviews.rend() && Shown < 15; ++It, ++Shown)
	{
		FString Stars;
		for (int32 I = 0; I < 5; ++I)
		{
			Stars += I < It->stars ? TEXT("*") : TEXT(".");
		}
		Add(Reviews, Para(FString::Printf(TEXT("%s  %s  (%s) %s"), *Stars, *S(gp::isoDay(It->day)), *S(D.segments[static_cast<size_t>(It->segment)].name), *S(It->text)),
			It->stars >= 4 ? ColGood : (It->stars <= 2 ? ColBad : ColText), 10), 1.f);
	}
	if (Shown == 0)
	{
		Add(Reviews, Text(TEXT("No reviews yet."), 10, false, ColDim));
	}
	Add(Box, Panel(Reviews, TEXT("Latest reviews")), 10.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// City map and businesses for sale
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildCity()
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("City plan"), TEXT("Pick what you want to open and the map lights up the places that fit.")), 4.f);

	const int32 SelLot = Inputs.Contains(TEXT("city_lot")) ? FCString::Atoi(*Inputs.FindRef(TEXT("city_lot"))) : -1;
	const int32 NumTypes = static_cast<int32>(D.types.size());
	const int32 FindType = Inputs.Contains(TEXT("city_find")) ? FMath::Clamp(FCString::Atoi(*Inputs.FindRef(TEXT("city_find"))), -1, NumTypes - 1) : -1;
	TSet<int32> FitSpaces;
	if (FindType >= 0)
	{
		for (const gp::Id Sid : W->vacantSpacesFor(FindType))
		{
			FitSpaces.Add(static_cast<int32>(Sid));
		}
	}
	// Drill down: whole city, then one district, then a lot, then a unit.
	const int32 NumDistricts = static_cast<int32>(D.districts.size());
	const int32 SelDistrict = Inputs.Contains(TEXT("city_district")) ? FMath::Clamp(FCString::Atoi(*Inputs.FindRef(TEXT("city_district"))), -1, NumDistricts - 1) : -1;
	const int32 SelUnit = Inputs.Contains(TEXT("city_unit")) ? FCString::Atoi(*Inputs.FindRef(TEXT("city_unit"))) : -1;
	const float CellPx = SelDistrict < 0 ? 16.f : 56.f;
	int32 MinGX = 1 << 20;
	int32 MinGY = 1 << 20;
	if (SelDistrict >= 0)
	{
		for (const gp::Lot& L : W->lots)
		{
			if (L.district == SelDistrict)
			{
				MinGX = FMath::Min(MinGX, static_cast<int32>(L.gx));
				MinGY = FMath::Min(MinGY, static_cast<int32>(L.gy));
			}
		}
	}

	double MaxHomes = 1.0;
	for (const gp::Lot& L : W->lots)
	{
		MaxHomes = FMath::Max(MaxHomes, L.households);
	}
	TArray<FGrandPlanLot> MapLots;
	for (const gp::Lot& L : W->lots)
	{
		if (SelDistrict >= 0 && L.district != SelDistrict)
		{
			continue;
		}
		FGrandPlanLot Ml;
		Ml.Id = L.id;
		Ml.GX = SelDistrict >= 0 ? L.gx - MinGX : L.gx;
		Ml.GY = SelDistrict >= 0 ? L.gy - MinGY : L.gy;
		Ml.Zone = static_cast<int32>(L.zone);
		Ml.Density = static_cast<float>(L.households / MaxHomes);
		Ml.bMine = L.owner == gp::kPlayerLandlord;
		Ml.bForSale = L.forSale && L.owner != gp::kPlayerLandlord;
		Ml.bSelected = L.id == SelLot;
		for (const gp::Id Sid : L.units)
		{
			const gp::Space& Sp = W->spaces[static_cast<size_t>(Sid)];
			// Three unit colours only: empty, someone else's business, yours.
			FLinearColor C(0.08f, 0.09f, 0.11f, 1.f);
			if (Sp.tenant != gp::kNoId)
			{
				const gp::Business& T = W->businesses[static_cast<size_t>(Sp.tenant)];
				C = T.playerOwned ? GPStyle::Good : (FindType >= 0 && T.type == FindType ? FLinearColor(0.85f, 0.35f, 0.32f, 1.f) : FLinearColor(0.52f, 0.57f, 0.65f, 1.f));
				Ml.bMyBusiness = Ml.bMyBusiness || T.playerOwned;
			}
			else if (FitSpaces.Contains(static_cast<int32>(Sid)))
			{
				C = GPStyle::Accent;
				Ml.bMatch = true;
			}
			Ml.Units.Add(C);
			Ml.UnitBuilding.Add(Sp.readyDay > W->today());
		}
		Ml.bDim = FindType >= 0 && !Ml.bMatch && !Ml.bMyBusiness && L.zone != gp::Zone::Residential;
		MapLots.Add(Ml);
	}
	TArray<FGrandPlanMapDistrict> Names;
	for (int32 Di = 0; Di < NumDistricts; ++Di)
	{
		const gp::DistrictDef& Dist = D.districts[static_cast<size_t>(Di)];
		if (SelDistrict >= 0)
		{
			continue; // zoomed in: the breadcrumb names the district
		}
		FGrandPlanMapDistrict Md;
		Md.X = static_cast<float>(Dist.x);
		Md.Y = static_cast<float>(Dist.y);
		Md.Name = S(Dist.name);
		Names.Add(Md);
	}

	// Legend and zoom
	TSharedRef<SWrapBox> Legend = SNew(SWrapBox).UseAllottedSize(true);
	auto LegendPill = [&Legend](const FString& Label, const FLinearColor& C)
	{
		Legend->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Pill(Label, C)];
	};
	LegendPill(TEXT("Homes"), FLinearColor(0.62f, 0.50f, 0.38f, 1.f));
	LegendPill(TEXT("Shop street"), FLinearColor(0.35f, 0.50f, 0.75f, 1.f));
	LegendPill(TEXT("Warehouses"), FLinearColor(0.60f, 0.58f, 0.45f, 1.f));
	LegendPill(TEXT("Park"), FLinearColor(0.35f, 0.65f, 0.40f, 1.f));
	LegendPill(TEXT("Yours"), GPStyle::Good);
	LegendPill(TEXT("Other business"), FLinearColor(0.52f, 0.57f, 0.65f, 1.f));
	if (FindType >= 0)
	{
		LegendPill(TEXT("Fits you"), GPStyle::Accent);
		LegendPill(TEXT("Competitor"), FLinearColor(0.85f, 0.35f, 0.32f, 1.f));
	}
	LegendPill(TEXT("$ for sale"), GPStyle::Warn);

	// "What do you want to open?" picker: the simplest way in.
	TSharedRef<SHorizontalBox> FindRow = HBox();
	AddRow(FindRow, Text(TEXT("Find a place for"), 12, true), 8.f);
	auto SetFind = [this](int32 T) { Inputs.Add(TEXT("city_find"), FString::FromInt(T)); Inputs.Remove(TEXT("city_lot")); bNeedsRebuild = true; };
	const int32 PrevType = FindType < 0 ? NumTypes - 1 : (FindType + NumTypes - 1) % NumTypes;
	const int32 NextType = FindType < 0 ? 0 : (FindType + 1) % NumTypes;
	AddRow(FindRow, Btn(TEXT("<"), [SetFind, PrevType]() { SetFind(PrevType); }, GPStyle::EButton::Ghost), 4.f);
	AddRow(FindRow, SNew(SBox).WidthOverride(190.f).HAlign(HAlign_Center)[Text(FindType >= 0 ? S(D.types[static_cast<size_t>(FindType)].name) : FString(TEXT("anything (show all)")), 12, true,
		FindType >= 0 ? FLinearColor::White : ColDim)], 4.f);
	AddRow(FindRow, Btn(TEXT(">"), [SetFind, NextType]() { SetFind(NextType); }, GPStyle::EButton::Ghost), 12.f);
	if (FindType >= 0)
	{
		AddRow(FindRow, Btn(TEXT("Show everything"), [SetFind]() { SetFind(-1); }, GPStyle::EButton::Ghost), 12.f);
		AddRow(FindRow, Text(FString::Printf(TEXT("%d empty places fit"), FitSpaces.Num()), 11, false, FitSpaces.Num() > 0 ? ColGood : ColWarn), 0.f);
	}
	Add(Box, Panel(FindRow), 8.f);

	// Best spots for the chosen type: estimated sales after rent, as ranges you can narrow.
	if (FindType >= 0 && FitSpaces.Num() > 0)
	{
		struct FSpot { gp::Id Space; double Score; };
		TArray<FSpot> Spots;
		for (const int32 Sid : FitSpaces)
		{
			const gp::SpotReport Rep = W->spotReport(FindType, Sid);
			Spots.Add(FSpot{Sid, Rep.salesMid * 30.4 - gp::toDollars(Rep.rentMonthly) + (Rep.equipmentReady ? 1500.0 : 0.0)});
		}
		Spots.Sort([](const FSpot& L, const FSpot& R) { return L.Score > R.Score; });
		TSharedRef<SWrapBox> Cards = SNew(SWrapBox).UseAllottedSize(true);
		for (int32 Si = 0; Si < FMath::Min(4, Spots.Num()); ++Si)
		{
			Cards->AddSlot().Padding(FMargin(0.f, 0.f, 10.f, 10.f))[SNew(SBox).WidthOverride(250.f)[Panel(BuildSpotReport(FindType, Spots[Si].Space, true))]];
		}
		Add(Box, Panel(Cards, TEXT("Best places to open"), TEXT("Ranked by expected sales after rent. Every figure is an estimate: walk the block or buy a market study to narrow it, and expect surprises anyway.")), 8.f);
	}
	// Breadcrumb: Calder > district > lot > unit.
	TSharedRef<SHorizontalBox> ZoomRow = HBox();
	AddRow(ZoomRow, Btn(TEXT("Calder"), [this]() { Inputs.Remove(TEXT("city_district")); Inputs.Remove(TEXT("city_lot")); Inputs.Remove(TEXT("city_unit")); bNeedsRebuild = true; },
		SelDistrict < 0 ? GPStyle::EButton::Primary : GPStyle::EButton::Ghost), 4.f);
	if (SelDistrict >= 0)
	{
		AddRow(ZoomRow, Text(TEXT(">"), 11, false, ColDim), 4.f);
		AddRow(ZoomRow, Btn(S(D.districts[static_cast<size_t>(SelDistrict)].name), [this]() { Inputs.Remove(TEXT("city_lot")); Inputs.Remove(TEXT("city_unit")); bNeedsRebuild = true; },
			SelLot < 0 ? GPStyle::EButton::Primary : GPStyle::EButton::Ghost), 4.f);
	}
	if (SelLot >= 0 && SelLot < static_cast<int32>(W->lots.size()))
	{
		AddRow(ZoomRow, Text(TEXT(">"), 11, false, ColDim), 4.f);
		AddRow(ZoomRow, Text(FString::Printf(TEXT("%s lot"), ANSI_TO_TCHAR(gp::zoneName(W->lots[static_cast<size_t>(SelLot)].zone))), 11, true, FLinearColor::White), 4.f);
	}
	AddRow(ZoomRow, Text(SelDistrict < 0 ? FString(TEXT("Click anywhere to zoom into that district.")) : FString(TEXT("Click a lot to see its units.")), 10, false, ColDim), 0.f);

	TSharedRef<SVerticalBox> MapBox = Column();
	Add(MapBox, ZoomRow, 6.f);
	Add(MapBox, SNew(SScrollBox).Orientation(Orient_Horizontal)
		+ SScrollBox::Slot()
		[
			SNew(SGrandPlanLotMap).Lots(MapLots).Districts(Names).Cell(CellPx)
			.Columns(SelDistrict >= 0 ? gp::kLotsPerSide : W->mapWidth()).Rows(SelDistrict >= 0 ? gp::kLotsPerSide : W->mapHeight()).BlockSide(gp::kLotsPerSide)
			.OnPick([this, SelDistrict](int32 LotId)
			{
				const gp::World* Wp = Sim();
				if (SelDistrict < 0 && Wp && LotId >= 0 && LotId < static_cast<int32>(Wp->lots.size()))
				{
					Inputs.Add(TEXT("city_district"), FString::FromInt(Wp->lots[static_cast<size_t>(LotId)].district));
				}
				else
				{
					Inputs.Add(TEXT("city_lot"), FString::FromInt(LotId));
				}
				Inputs.Remove(TEXT("city_unit"));
				bNeedsRebuild = true;
			})
		], 8.f);
	Add(MapBox, Legend, 4.f);

	// The selected lot
	TSharedRef<SVerticalBox> Info = Column();
	if (SelLot < 0 || SelLot >= static_cast<int32>(W->lots.size()))
	{
		Add(Info, HintPara(SelDistrict < 0 ? TEXT("Click the map to zoom into a district.") : TEXT("Click a lot to see what is there, who owns it, and what you can do with it.")));
		if (SelDistrict >= 0)
		{
			const gp::DistrictDef& Dz = D.districts[static_cast<size_t>(SelDistrict)];
			int32 Biz = 0;
			int32 Vacant = 0;
			for (const gp::Space& Sp : W->spaces)
			{
				if (Sp.district != SelDistrict) continue;
				Biz += Sp.tenant != gp::kNoId ? 1 : 0;
				Vacant += Sp.tenant == gp::kNoId && Sp.readyDay <= W->today() ? 1 : 0;
			}
			Add(Info, Text(S(Dz.name), 14, true, FLinearColor::White), 8.f);
			Add(Info, Text(FString::Printf(TEXT("%s residents, %s jobs, rent level x%.1f"), *Num(Dz.residents), *Num(Dz.jobs), Dz.rentMult), 10, false, ColDim), 2.f);
			Add(Info, Text(FString::Printf(TEXT("%d businesses, %d empty units"), Biz, Vacant), 10, false, ColText), 2.f);
		}
	}
	else
	{
		const gp::Lot& L = W->lots[static_cast<size_t>(SelLot)];
		const gp::DistrictDef& Dist = D.districts[static_cast<size_t>(L.district)];
		Add(Info, Text(FString::Printf(TEXT("%s lot in %s"), ANSI_TO_TCHAR(gp::zoneName(L.zone)), *S(Dist.name)), 13, true, FLinearColor::White), 2.f);
		Add(Info, Text(FString::Printf(TEXT("%s sq ft of land, rent level x%.1f"), *Num(L.landSqft), Dist.rentMult), 10, false, ColDim), 8.f);
		if (L.zone == gp::Zone::Residential)
		{
			Add(Info, Para(FString::Printf(TEXT("About %s households live here. Homes are not for sale to you; they are your customers. Districts with more homes send more people to nearby shops."),
				*Num(L.households)), ColText, 10));
		}
		else if (L.zone == gp::Zone::Park)
		{
			Add(Info, Para(TEXT("A public park."), ColText, 10));
		}
		else
		{
			FString Allowed;
			for (int32 T = 0; T < static_cast<int32>(D.types.size()); ++T)
			{
				if (W->typeAllowedIn(T, L.zone))
				{
					Allowed += (Allowed.IsEmpty() ? TEXT("") : TEXT(", ")) + S(D.types[static_cast<size_t>(T)].name);
				}
			}
			Add(Info, HintPara(TEXT("Zoning allows: ") + Allowed + TEXT(".")), 6.f);
			const bool bMine = L.owner == gp::kPlayerLandlord;
			const gp::Money Price = W->lotPrice(L);
			Add(Info, Text(bMine ? FString(TEXT("Owner: you")) : FString::Printf(TEXT("Owner: %s"), *S(W->landlords[static_cast<size_t>(FMath::Max<int64>(0, L.owner))].name)),
				10, true), 2.f);
			Add(Info, Text(FString::Printf(TEXT("Value about %s"), *M(Price)), 10, false, ColDim), 6.f);
			if (!bMine && L.forSale)
			{
				Add(Info, Button(FString::Printf(TEXT("Buy it for %s "), *MS(Price)) + TimeCost("buy_lot"), [this, SelLot]() { Run(Sim()->buyLot(SelLot)); },
					W->personalCash() >= Price), 6.f);
				Add(Info, HintPara(TEXT("Paid from your personal account. You become the landlord: tenants pay you rent on the 1st.")), 6.f);
			}
			else if (!bMine)
			{
				Add(Info, HintPara(TEXT("Not for sale right now. Owners list properties from time to time.")), 6.f);
			}
			if (bMine)
			{
				TSharedRef<SWrapBox> BuildRow = SNew(SWrapBox).UseAllottedSize(true);
				const TArray<FString> Kinds = L.zone == gp::Zone::Industrial ? TArray<FString>{TEXT("industrial")} : TArray<FString>{TEXT("retail"), TEXT("restaurant")};
				for (const FString& K : Kinds)
				{
					const double UnitSqft = K == TEXT("industrial") ? 4000.0 : (K == TEXT("restaurant") ? 1600.0 : 1500.0);
					const std::string KindStd = Std(K);
					BuildRow->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(FString::Printf(TEXT("Build a %s unit, %s"), *K, *MS(W->constructionCost(KindStd, UnitSqft))),
						[this, SelLot, KindStd]() { Run(Sim()->buildOnLot(SelLot, 1, KindStd)); }, GPStyle::EButton::Secondary)];
				}
				Add(Info, BuildRow, 4.f);
				Add(Info, HintPara(TEXT("Construction takes about 75 days. Buildings may cover 60% of the lot. Property tax is about 1.2% of the value a year.")), 6.f);
			}
			// Units: pick one to see everything about it.
			for (const gp::Id Sid : L.units)
			{
				const gp::Space& Sp = W->spaces[static_cast<size_t>(Sid)];
				TSharedRef<SVerticalBox> Unit = Column();
				FString Head = FString::Printf(TEXT("%s unit, %s sq ft, $%.2f/sq ft a year"), *S(Sp.kind), *Num(Sp.sqft), Sp.rentPerSqftYear);
				if (static_cast<int32>(Sid) != SelUnit)
				{
					const FString Who = Sp.tenant != gp::kNoId ? S(W->businesses[static_cast<size_t>(Sp.tenant)].name) : (Sp.readyDay > W->today() ? FString(TEXT("being built")) : FString(TEXT("vacant")));
					Add(Info, Btn(Head + TEXT("  -  ") + Who, [this, Sid]() { Inputs.Add(TEXT("city_unit"), FString::FromInt(static_cast<int32>(Sid))); bNeedsRebuild = true; },
						Sp.tenant == gp::kNoId && Sp.readyDay <= W->today() ? GPStyle::EButton::Secondary : GPStyle::EButton::Ghost), 4.f);
					continue;
				}
				Add(Unit, Text(Head, 11, true, FLinearColor::White), 2.f);
				if (Sp.readyDay > W->today())
				{
					Add(Unit, Text(TEXT("Under construction until ") + S(gp::isoDay(Sp.readyDay)), 10, false, GPStyle::Warn), 2.f);
				}
				else if (Sp.tenant != gp::kNoId)
				{
					const gp::Business& T = W->businesses[static_cast<size_t>(Sp.tenant)];
					Add(Unit, Text(FString::Printf(TEXT("%s (%s)%s"), *S(T.name), *S(D.types[static_cast<size_t>(T.type)].name), T.playerOwned ? TEXT(", yours") : TEXT("")), 10, false,
						T.playerOwned ? ColGood : ColText), 2.f);
				}
				else
				{
					FString Fitted = TEXT("Vacant.");
					if (Sp.fittedType >= 0)
					{
						Fitted += FString::Printf(TEXT(" Equipment left: %s tier %d at %.0f%%."), *S(D.types[static_cast<size_t>(Sp.fittedType)].name), Sp.fittedTier, Sp.fittedCondition * 100.0);
					}
					else if (Sp.lastType >= 0)
					{
						Fitted += FString::Printf(TEXT(" Built out for a %s."), *S(D.types[static_cast<size_t>(Sp.lastType)].name));
					}
					Add(Unit, Text(Fitted, 10, false, ColDim), 4.f);
					if (FindType >= 0 && W->spaceFits(FindType, Sid))
					{
						Add(Unit, BuildSpotReport(FindType, Sid, false), 6.f);
					}
					TSharedRef<SWrapBox> Acts = SNew(SWrapBox).UseAllottedSize(true);
					// Plan a new business here: pick the first type the space fits.
					int32 FirstFit = FindType >= 0 && W->spaceFits(FindType, Sid) ? FindType : -1;
					for (int32 T = 0; T < static_cast<int32>(D.types.size()) && FirstFit < 0; ++T)
					{
						if (W->spaceFits(T, Sid))
						{
							FirstFit = Sp.fittedType >= 0 && W->spaceFits(Sp.fittedType, Sid) ? Sp.fittedType : T;
						}
					}
					if (FirstFit >= 0)
					{
						Acts->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(FirstFit == FindType ? TEXT("Open a ") + S(D.types[static_cast<size_t>(FirstFit)].name) + TEXT(" here") : FString(TEXT("Plan a business here")), [this, Sid, FirstFit, LotDistrict = L.district]()
						{
							PlanType = FirstFit;
							PlanDistrict = LotDistrict;
							PlanSpace = Sid;
							SelectedBusiness = -2;
							Screen = EGrandPlanScreen::Business;
							bNeedsRebuild = true;
						}, GPStyle::EButton::Secondary)];
					}
					for (const gp::Id Mine : W->playerBusinesses())
					{
						const gp::Business& Mb = W->businesses[static_cast<size_t>(Mine)];
						if (!W->spaceFits(Mb.type, Sid) || (Mb.state != gp::BizState::Open && Mb.state != gp::BizState::Setup))
						{
							continue;
						}
						const FString QuoteKey = FString::Printf(TEXT("move_%d_%d"), Mine, Sid);
						const bool bOpen = Inputs.Contains(QuoteKey);
						Acts->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(TEXT("Move ") + S(Mb.name) + TEXT(" here"), [this, QuoteKey, bOpen]()
						{
							if (bOpen) { Inputs.Remove(QuoteKey); } else { Inputs.Add(QuoteKey, TEXT("1")); }
							bNeedsRebuild = true;
						}, bOpen ? GPStyle::EButton::Primary : GPStyle::EButton::Ghost)];
						if (bOpen)
						{
							const std::vector<gp::MoveQuote> Quotes = W->quoteMoves(Mine, Sid);
							TSharedRef<SVerticalBox> QBox = Column();
							Add(QBox, Text(TEXT("Moving quotes"), 10, true), 2.f);
							for (int32 Qi = 0; Qi < static_cast<int32>(Quotes.size()); ++Qi)
							{
								const gp::MoveQuote& Q = Quotes[static_cast<size_t>(Qi)];
								Add(QBox, Btn(FString::Printf(TEXT("%s\n%s, closed %d days, %.0f%% careful") /* two lines: the side panel is only 380 px wide */, *S(Q.name), *M(Q.price), Q.days, Q.reliability * 100.0),
									[this, Mine, Sid, Qi, QuoteKey]() { Run(Sim()->relocate(Mine, Sid, Qi)); Inputs.Remove(QuoteKey); }, GPStyle::EButton::Ghost), 2.f);
							}
							Add(Unit, QBox, 4.f);
						}
					}
					Add(Unit, Acts, 0.f);
				}
				Add(Info, Panel(Unit), 6.f);
			}
		}
	}

	TSharedRef<SHorizontalBox> Split = HBox();
	Split->AddSlot().FillWidth(1.f)[Panel(MapBox)];
	Split->AddSlot().AutoWidth().Padding(FMargin(10.f, 0.f, 0.f, 0.f))[SNew(SBox).WidthOverride(380.f)[Panel(Info, TEXT("Selected lot"))]];
	Add(Box, Split, 10.f);

	TSharedRef<SVerticalBox> Sale = Column();
	TSharedRef<SGridPanel> Grid = SNew(SGridPanel).FillColumn(0, 1.f);
	const TCHAR* Headers[] = {TEXT("Name"), TEXT("Type"), TEXT("District"), TEXT("Sales, last 30 days"), TEXT("Asking"), TEXT("")};
	for (int32 C = 0; C < static_cast<int32>(UE_ARRAY_COUNT(Headers)); ++C)
	{
		HeaderCell(Grid, C, Headers[C]);
	}
	int32 Row = 0;
	for (const gp::Id Bid : W->businessesForSale())
	{
		const gp::Business& B = W->businesses[static_cast<size_t>(Bid)];
		gp::Money Sales = 0;
		const int32 N = static_cast<int32>(B.history.size());
		for (int32 I = FMath::Max(0, N - 30); I < N; ++I)
		{
			Sales += B.history[static_cast<size_t>(I)].revenue;
		}
		++Row;
		Cell(Grid, 0, Row, Text(S(B.name)));
		Cell(Grid, 1, Row, Text(S(D.types[static_cast<size_t>(B.type)].name), 10, false, ColDim));
		Cell(Grid, 2, Row, Text(S(D.districts[static_cast<size_t>(B.district)].name), 10, false, ColDim));
		Cell(Grid, 3, Row, Text(MS(Sales)));
		Cell(Grid, 4, Row, Text(MS(B.askingPrice), 11, true));
		Cell(Grid, 5, Row, Button(TEXT("Buy"), [this, Bid]() { Run(Sim()->buyBusiness(Bid)); }, W->personalCash() >= B.askingPrice));
	}
	if (Row == 0)
	{
		Cell(Grid, 0, 1, Text(TEXT("Nothing listed right now."), 10, false, ColDim));
	}
	Add(Sale, Grid);
	Add(Sale, HintPara(TEXT("Buying uses your personal account. Borrow personally on the Banking screen first.")));
	Add(Box, Panel(Sale, TEXT("Businesses for sale"), TEXT("comes with staff, stock, lease and any debts ") + TimeCost("buy_business")), 10.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Inbox and news
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildInbox()
{
	gp::World* W = Sim();
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Inbox"), TEXT("Decisions and letters. Anything you do not answer gets the default at its deadline.")), 4.f);
	int32 Shown = 0;
	for (auto It = W->inbox.rbegin(); It != W->inbox.rend() && Shown < 60; ++It, ++Shown)
	{
		const gp::InboxItem& Item = *It;
		const bool bOpen = !Item.resolved && !Item.options.empty();
		TSharedRef<SVerticalBox> ItemBox = Column();
		TSharedRef<SHorizontalBox> TitleRow = HBox();
		AddFill(TitleRow, Text(S(Item.title), 12, true, FLinearColor::White));
		AddRow(TitleRow, bOpen ? Pill(TEXT("Needs a decision"), GPStyle::Warn) : Pill(S(gp::isoDay(Item.day)), GPStyle::Faint), 0.f);
		Add(ItemBox, TitleRow, 0.f);
		Add(ItemBox, HintPara(S(Item.body)), 6.f);
		if (!Item.options.empty())
		{
			if (Item.resolved)
			{
				Add(ItemBox, Text(TEXT("Decided: ") + S(Item.options[static_cast<size_t>(FMath::Max(0, Item.choice))]), 10, false, ColGood));
			}
			else
			{
				TSharedRef<SHorizontalBox> Options = HBox();
				for (int32 O = 0; O < static_cast<int32>(Item.options.size()); ++O)
				{
					const gp::Id ItemId = Item.id;
					AddRow(Options, Btn(S(Item.options[static_cast<size_t>(O)]), [this, ItemId, O]() { Run(Sim()->answerInbox(ItemId, O)); },
						O == 0 ? GPStyle::EButton::Primary : GPStyle::EButton::Secondary));
				}
				Add(ItemBox, Options, 8.f);
				Add(ItemBox, Text(FString::Printf(TEXT("If you do not answer by %s's midnight run: %s"), *S(gp::formatDay(Item.deadline)),
					*S(Item.options[static_cast<size_t>(Item.defaultOption)])), 9, false, ColDim));
			}
		}
		Add(Box, Panel(ItemBox), 8.f);
	}
	if (Shown == 0)
	{
		Add(Box, Panel(HintPara(TEXT("Your inbox is empty."))));
	}
	return Box;
}

TSharedRef<SWidget> SGrandPlanRoot::BuildNews()
{
	gp::World* W = Sim();
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Calder today"), TEXT("What the local press is reporting, and what people are saying about it.")), 4.f);
	const FString Topic = Inputs.Contains(TEXT("news_topic")) ? Inputs.FindRef(TEXT("news_topic")) : FString();
	TSharedRef<SWrapBox> Topics = SNew(SWrapBox).UseAllottedSize(true);
	const TCHAR* TopicList[] = {TEXT(""), TEXT("Your business"), TEXT("Openings"), TEXT("Closures"), TEXT("Rivals"), TEXT("Deals"), TEXT("Economy"), TEXT("Market"), TEXT("People"), TEXT("City"), TEXT("Reviews")};
	for (const TCHAR* Tp : TopicList)
	{
		const FString TpS = Tp;
		Topics->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(TpS.IsEmpty() ? FString(TEXT("Everything")) : TpS,
			[this, TpS]() { Inputs.Add(TEXT("news_topic"), TpS); bNeedsRebuild = true; }, Topic == TpS ? GPStyle::EButton::Primary : GPStyle::EButton::Ghost)];
	}
	Add(Box, Topics, 8.f);

	// City calendar: what is coming up and what is on now.
	{
		const gp::Day Today = W->today();
		TSharedRef<SWrapBox> Cal = SNew(SWrapBox).UseAllottedSize(true);
		int32 Shown = 0;
		for (const gp::CityEvent& Ev : W->events)
		{
			if (Ev.end < Today)
			{
				continue;
			}
			const gp::EventDef& Def = W->data.events[static_cast<size_t>(Ev.def)];
			const bool bNow = Ev.start <= Today;
			const FLinearColor Tone = Def.mult >= 1.0 && Def.othersMult >= 0.95 ? GPStyle::Good : (Def.mult < 1.0 ? GPStyle::Bad : GPStyle::Warn);
			TSharedRef<SVerticalBox> EvBox = Column();
			Add(EvBox, Pill(bNow ? FString(TEXT("On now")) : FString::Printf(TEXT("In %d day%s"), Ev.start - Today, Ev.start - Today == 1 ? TEXT("") : TEXT("s")), bNow ? GPStyle::Accent : GPStyle::Muted), 4.f);
			Add(EvBox, Text(S(Def.name), 12, true, FLinearColor::White), 2.f);
			Add(EvBox, Text(S(W->eventDistrictName(Ev)) + TEXT(", ") + S(gp::isoDay(Ev.start)) + (Ev.end > Ev.start ? TEXT(" to ") + S(gp::isoDay(Ev.end)) : FString()), 10, false, ColDim), 2.f);
			FString Who;
			for (const std::string& Tid : Def.types)
			{
				const int32 Ti = W->data.typeIndex(Tid);
				if (Ti >= 0)
				{
					Who += (Who.IsEmpty() ? TEXT("") : TEXT(", ")) + S(W->data.types[static_cast<size_t>(Ti)].name);
				}
			}
			Add(EvBox, Text(FString::Printf(TEXT("%+.0f%% for %s"), (Def.mult - 1.0) * 100.0, Who.IsEmpty() ? TEXT("every business there") : *Who), 10, false, Tone), 0.f);
			Cal->AddSlot().Padding(FMargin(0.f, 0.f, 8.f, 8.f))[SNew(SBox).WidthOverride(260.f)[Panel(EvBox)]];
			++Shown;
		}
		if (Shown > 0)
		{
			Add(Box, Panel(Cal, TEXT("City calendar"), TEXT("festivals, storms and road works move customers; plan stock and shifts")), 8.f);
		}
	}

	TSharedRef<SVerticalBox> Press = Column();
	TSharedRef<SVerticalBox> Social = Column();
	int32 PressShown = 0;
	int32 SocialShown = 0;
	for (auto It = W->news.rbegin(); It != W->news.rend() && (PressShown < 60 || SocialShown < 80); ++It)
	{
		const FString Category = S(It->category);
		if (!Topic.IsEmpty() && Category != Topic)
		{
			continue;
		}
		const FLinearColor Tone = NewsTone(Category);
		if (!It->social && PressShown < 60)
		{
			++PressShown;
			TSharedRef<SVerticalBox> Story = Column();
			TSharedRef<SHorizontalBox> Top = HBox();
			AddRow(Top, Text(S(It->outlet.empty() ? std::string("The Calder Courier") : It->outlet), 10, true, Tone), 8.f);
			AddRow(Top, Text(S(gp::formatDay(It->day)), 9, false, ColDim), 8.f);
			AddRow(Top, Pill(Category, Tone), 0.f);
			Add(Story, Top, 0.f);
			Add(Story, Para(S(It->headline.empty() ? It->text : It->headline), FLinearColor::White, 13), 3.f);
			if (!It->headline.empty() && It->headline != It->text)
			{
				Add(Story, HintPara(S(It->text)), 3.f);
			}
			Add(Story, Text(FString::Printf(TEXT("%d reactions   %d shares   %d comments"), It->likes, It->shares, It->replies), 9, false, GPStyle::Faint), 4.f);
			Add(Press, Panel(Story), 6.f);
		}
		else if (It->social && SocialShown < 80)
		{
			++SocialShown;
			TSharedRef<SHorizontalBox> Post = HBox();
			const FString Who = S(It->outlet);
			// Avatar: a coloured disc with the first letter.
			const FLinearColor Avatar = GPStyle::TypeColor(static_cast<int32>(GetTypeHash(Who) % 16u));
			Post->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(FMargin(0.f, 2.f, 8.f, 0.f))
			[
				SNew(SBox).WidthOverride(30.f).HeightOverride(30.f)
				[
					SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::Pill)).BorderBackgroundColor(Avatar).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						TextLabel(Who.Left(1), 12, true, FLinearColor::White)
					]
				]
			];
			TSharedRef<SVerticalBox> Body = Column();
			TSharedRef<SHorizontalBox> Name = HBox();
			AddRow(Name, Text(Who, 10, true, FLinearColor::White), 6.f);
			AddRow(Name, Text(TEXT("@") + S(It->handle), 9, false, ColDim), 6.f);
			AddRow(Name, Text(S(gp::isoDay(It->day)), 9, false, GPStyle::Faint), 0.f);
			Add(Body, Name, 0.f);
			Add(Body, Para(S(It->text), ColText, 10), 2.f);
			Add(Body, Text(FString::Printf(TEXT("%d likes   %d reposts   %d replies"), It->likes, It->shares, It->replies), 9, false, GPStyle::Faint), 2.f);
			Post->AddSlot().FillWidth(1.f)[Body];
			Add(Social, Post, 10.f);
		}
	}
	if (PressShown == 0)
	{
		Add(Press, HintPara(TEXT("No stories on this topic yet.")));
	}
	if (SocialShown == 0)
	{
		Add(Social, HintPara(TEXT("Nobody is talking about this yet.")));
	}
	TSharedRef<SHorizontalBox> Cols = HBox();
	Cols->AddSlot().FillWidth(1.f)[Panel(Press, TEXT("Press"), TEXT("local papers, radio, TV and blogs"))];
	Cols->AddSlot().FillWidth(0.75f).Padding(FMargin(10.f, 0.f, 0.f, 0.f))[Panel(Social, TEXT("Social"), TEXT("what people are posting"))];
	Add(Box, Cols, 10.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Development controls
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildDev()
{
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Dev controls"), TEXT("Development builds only.")), 4.f);
	Add(Box, HintPara(TEXT("Running midnight early moves the world ahead of the real calendar. The real clock then waits until the calendar catches up before it runs the next midnight.")));
	TSharedRef<SHorizontalBox> DevRow = HBox();
	AddRow(DevRow, PrimaryButton(TEXT("Run midnight now"), [this]() { if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get()) Sub->DevRunMidnights(1); }));
	AddRow(DevRow, Button(TEXT("Fast-forward 7 days"), [this]() { if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get()) Sub->DevRunMidnights(7); }));
	AddRow(DevRow, Button(TEXT("Fast-forward 30 days"), [this]() { if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get()) Sub->DevRunMidnights(30); }));
	AddRow(DevRow, Button(TEXT("Save now"), [this]() { if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get()) Sub->SaveNow(); }));
	Add(Box, DevRow, 10.f);
	TSharedRef<SHorizontalBox> Reset = SNew(SHorizontalBox);
	AddRow(Reset, Text(TEXT("Type NEW to replace this city with a new one:")));
	AddRow(Reset, Input(TEXT("dev_new"), TEXT(""), 70.f));
	AddRow(Reset, Button(TEXT("Start a new world"), [this]()
	{
		if (InputValue(TEXT("dev_new")) == TEXT("NEW"))
		{
			Inputs.Remove(TEXT("dev_new"));
			SelectedBusiness = gp::kNoId;
			if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get()) Sub->StartNewWorld();
		}
	}));
	Add(Box, Reset);
	return Panel(Box);
}
