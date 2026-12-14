#include "UI/SGrandPlanRoot.h"

#include "GrandPlanSimSubsystem.h"
#include "UI/SGrandPlanCharts.h"

#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include <algorithm>
#include <string>

namespace
{
	const FLinearColor ColBackground(0.055f, 0.06f, 0.075f);
	const FLinearColor ColPanel(0.09f, 0.10f, 0.125f);
	const FLinearColor ColBar(0.035f, 0.04f, 0.05f);
	const FLinearColor ColText(0.86f, 0.88f, 0.92f);
	const FLinearColor ColDim(0.55f, 0.58f, 0.64f);
	const FLinearColor ColAccent(0.35f, 0.70f, 1.0f);
	const FLinearColor ColGood(0.40f, 0.85f, 0.50f);
	const FLinearColor ColBad(0.95f, 0.42f, 0.38f);
	const FLinearColor ColWarn(0.98f, 0.78f, 0.35f);

	FString S(const std::string& Value) { return FString(UTF8_TO_TCHAR(Value.c_str())); }
	FString M(gp::Money Value) { return S(gp::formatMoney(Value)); }
	FString MS(gp::Money Value) { return S(gp::formatMoneyShort(Value)); }
	FString Pct(double Value) { return FString::Printf(TEXT("%.0f%%"), Value * 100.0); }
	FString Num(double Value) { return FString::Printf(TEXT("%.0f"), Value); }
	FString Dollars(double Value) { return FString::Printf(TEXT("%.2f"), Value); }
	FString HourText(int32 Hour) { return FString::Printf(TEXT("%02d:00"), Hour); }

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

	TSharedRef<SWidget> Para(const FString& Value, FLinearColor Color = ColText, int32 Size = 11)
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Value))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", Size))
			.ColorAndOpacity(Color)
			.AutoWrapText(true);
	}

	TSharedRef<SVerticalBox> Column() { return SNew(SVerticalBox); }

	void Add(const TSharedRef<SVerticalBox>& Box, const TSharedRef<SWidget>& Widget, float Gap = 4.f)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(0.f, Gap * 0.5f))[Widget];
	}

	void AddRow(const TSharedRef<SHorizontalBox>& Row, const TSharedRef<SWidget>& Widget, float Gap = 6.f)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, Gap, 0.f))[Widget];
	}

	void Cell(const TSharedRef<SGridPanel>& Grid, int32 Col, int32 Row, const TSharedRef<SWidget>& Widget)
	{
		Grid->AddSlot(Col, Row).Padding(FMargin(6.f, 3.f)).VAlign(VAlign_Center)[Widget];
	}

	const char* ScreenName(EGrandPlanScreen Screen)
	{
		switch (Screen)
		{
		case EGrandPlanScreen::Briefing: return "Morning briefing";
		case EGrandPlanScreen::Business: return "Business";
		case EGrandPlanScreen::Products: return "Products and stock";
		case EGrandPlanScreen::Staff: return "Staff";
		case EGrandPlanScreen::Finance: return "Finance";
		case EGrandPlanScreen::Banking: return "Banking and you";
		case EGrandPlanScreen::Marketing: return "Marketing";
		case EGrandPlanScreen::City: return "City map";
		case EGrandPlanScreen::Inbox: return "Inbox";
		case EGrandPlanScreen::News: return "News feed";
		case EGrandPlanScreen::Dev: return "Dev controls";
		}
		return "";
	}
}

// ---------------------------------------------------------------------------------------
// Construction and layout
// ---------------------------------------------------------------------------------------

void SGrandPlanRoot::Construct(const FArguments& InArgs)
{
	SimSubsystem = InArgs._Sim;
	if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get())
	{
		WorldChangedHandle = Sub->OnWorldChanged.AddLambda([this]() { bNeedsRebuild = true; });
	}

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(&Fill)
		.BorderBackgroundColor(ColBackground)
		.Padding(0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[BuildTopBar()]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(190.f)[BuildMenu()]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(10.f))
				[
					SAssignNew(ContentArea, SBox)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 10.f, 10.f, 10.f))
				[
					SAssignNew(SideArea, SBox).WidthOverride(310.f)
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
	if (ContentArea.IsValid())
	{
		ContentArea->SetContent(
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				BuildScreen()
			]);
	}
	if (SideArea.IsValid())
	{
		SideArea->SetContent(BuildSidePanel());
	}
}

TSharedRef<SWidget> SGrandPlanRoot::Text(const FString& Value, int32 Size, bool bBold, FLinearColor Color) const
{
	return SNew(STextBlock)
		.Text(FText::FromString(Value))
		.Font(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size))
		.ColorAndOpacity(Color);
}

TSharedRef<SWidget> SGrandPlanRoot::Heading(const FString& Value) const
{
	return Text(Value, 16, true, FLinearColor::White);
}

TSharedRef<SWidget> SGrandPlanRoot::Button(const FString& Label, TFunction<void()> OnClick, bool bEnabled) const
{
	return SNew(SButton)
		.IsEnabled(bEnabled)
		.ContentPadding(FMargin(8.f, 3.f))
		.OnClicked_Lambda([OnClick]()
		{
			OnClick();
			return FReply::Handled();
		})
		[
			SNew(STextBlock)
			.Text(FText::FromString(Label))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
		];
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
			.Text_Lambda([this, Key]() { return FText::FromString(Inputs.FindRef(Key)); })
			.OnTextChanged_Lambda([this, Key](const FText& NewText) { Inputs.Add(Key, NewText.ToString()); })
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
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

TSharedRef<SWidget> SGrandPlanRoot::Panel(TSharedRef<SWidget> Content) const
{
	return SNew(SBorder)
		.BorderImage(&Fill)
		.BorderBackgroundColor(ColPanel)
		.Padding(FMargin(12.f, 10.f))
		[
			Content
		];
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
	auto Stat = [this](TFunction<FString()> Getter, FLinearColor Color) -> TSharedRef<SWidget>
	{
		return SNew(STextBlock)
			.Text_Lambda([Getter]() { return FText::FromString(Getter()); })
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
			.ColorAndOpacity(Color);
	};

	return SNew(SBorder)
		.BorderImage(&Fill)
		.BorderBackgroundColor(ColBar)
		.Padding(FMargin(14.f, 8.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 28.f, 0.f))
			[
				Text(TEXT("GRAND PLAN"), 14, true, ColAccent)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 28.f, 0.f))
			[
				Stat([this]() { gp::World* W = Sim(); return W ? S(gp::formatDay(W->today())) : FString(); }, ColText)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 28.f, 0.f))
			[
				Stat([this]()
				{
					gp::World* W = Sim();
					if (!W) return FString();
					const int32 Left = W->minutesLeft();
					return FString::Printf(TEXT("Your time today: %dh %02dm left"), Left / 60, Left % 60);
				}, ColWarn)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 28.f, 0.f))
			[
				Stat([this]()
				{
					UGrandPlanSimSubsystem* Sub = SimSubsystem.Get();
					if (!Sub) return FString();
					const FTimespan T = Sub->TimeUntilMidnight();
					return FString::Printf(TEXT("Midnight run in %dh %02dm"), static_cast<int32>(T.GetTotalHours()), T.GetMinutes());
				}, ColDim)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SSpacer)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 20.f, 0.f))
			[
				Stat([this]() { gp::World* W = Sim(); return W ? TEXT("You: ") + M(W->personalCash()) : FString(); }, ColGood)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				Stat([this]() { gp::World* W = Sim(); return W ? FString::Printf(TEXT("Credit score %d"), W->player.creditScore) : FString(); }, ColText)
			]
		];
}

TSharedRef<SWidget> SGrandPlanRoot::BuildMenu()
{
	TSharedRef<SVerticalBox> Box = Column();
	TArray<EGrandPlanScreen> Screens = {EGrandPlanScreen::Briefing, EGrandPlanScreen::Business, EGrandPlanScreen::Products,
		EGrandPlanScreen::Staff, EGrandPlanScreen::Finance, EGrandPlanScreen::Banking, EGrandPlanScreen::Marketing,
		EGrandPlanScreen::City, EGrandPlanScreen::Inbox, EGrandPlanScreen::News};
	UGrandPlanSimSubsystem* Sub = SimSubsystem.Get();
	if (Sub && Sub->DevControlsEnabled())
	{
		Screens.Add(EGrandPlanScreen::Dev);
	}
	for (const EGrandPlanScreen Item : Screens)
	{
		Box->AddSlot().AutoHeight().Padding(FMargin(8.f, 2.f))
		[
			SNew(SButton)
			.ContentPadding(FMargin(10.f, 6.f))
			.ButtonColorAndOpacity_Lambda([this, Item]() { return Screen == Item ? ColAccent : FLinearColor(0.25f, 0.27f, 0.32f); })
			.OnClicked_Lambda([this, Item]()
			{
				Go(Item);
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text_Lambda([this, Item]()
				{
					FString Label = S(ScreenName(Item));
					gp::World* W = Sim();
					if (Item == EGrandPlanScreen::Inbox && W && W->unreadInbox() > 0)
					{
						Label += FString::Printf(TEXT(" (%d)"), W->unreadInbox());
					}
					return FText::FromString(Label);
				})
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
			]
		];
	}
	return SNew(SBorder).BorderImage(&Fill).BorderBackgroundColor(ColBar).Padding(FMargin(0.f, 10.f))[Box];
}

TSharedRef<SWidget> SGrandPlanRoot::BuildSidePanel()
{
	UGrandPlanSimSubsystem* Sub = SimSubsystem.Get();
	gp::World* W = Sim();
	TSharedRef<SVerticalBox> Box = Column();
	if (Sub && !Sub->GetLastMessage().IsEmpty())
	{
		Add(Box, Panel(Para(Sub->GetLastMessage(), Sub->LastCommandFailed() ? ColBad : ColGood)));
	}
	if (!W)
	{
		return Box;
	}
	const int32 Free = W->assistantMinutesFree();
	Add(Box, Panel(
		SNew(SCheckBox)
		.IsEnabled(Free > 0)
		.IsChecked_Lambda([this]() { return bUseAssistant ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bUseAssistant = State == ECheckBoxState::Checked; bNeedsRebuild = true; })
		[
			Para(Free > 0 ? FString::Printf(TEXT("Give tasks to my assistant (5 min each, %dh %02dm of their day left)"), Free / 60, Free % 60)
				: FString(TEXT("No assistant yet. Hire one on the Staff screen to turn hours of work into 5-minute requests.")), ColDim, 10)
		]));

	TSharedRef<SVerticalBox> InboxBox = Column();
	Add(InboxBox, Text(TEXT("Needs a decision"), 12, true));
	int32 Shown = 0;
	for (auto It = W->inbox.rbegin(); It != W->inbox.rend() && Shown < 5; ++It)
	{
		if (It->resolved || It->options.empty())
		{
			continue;
		}
		Add(InboxBox, Para(S(It->title) + FString::Printf(TEXT(" (by %s)"), *S(gp::formatDay(It->deadline))), ColWarn, 10));
		++Shown;
	}
	if (Shown == 0)
	{
		Add(InboxBox, Para(TEXT("Nothing waiting."), ColDim, 10));
	}
	Add(InboxBox, Button(TEXT("Open inbox"), [this]() { Go(EGrandPlanScreen::Inbox); }));
	Add(Box, Panel(InboxBox));

	TSharedRef<SVerticalBox> NewsBox = Column();
	Add(NewsBox, Text(TEXT("Latest news"), 12, true));
	int32 NewsShown = 0;
	for (auto It = W->news.rbegin(); It != W->news.rend() && NewsShown < 6; ++It, ++NewsShown)
	{
		Add(NewsBox, Para(S(It->text), ColDim, 10));
	}
	Add(Box, Panel(NewsBox));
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
	Add(Box, Para(TEXT("You do not own a business yet.")));
	Add(Box, Button(TEXT("Plan your first business"), [this]() { SelectedBusiness = -2; Go(EGrandPlanScreen::Business); }));
	return Panel(Box);
}

TSharedRef<SWidget> SGrandPlanRoot::BuildBusinessPicker()
{
	gp::World* W = Sim();
	TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true);
	for (const gp::Id Id : W->playerBusinesses())
	{
		const gp::Business& B = W->businesses[static_cast<size_t>(Id)];
		Row->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 4.f))
		[
			SNew(SButton)
			.ContentPadding(FMargin(8.f, 3.f))
			.ButtonColorAndOpacity(Id == SelectedBusiness ? ColAccent : FLinearColor(0.25f, 0.27f, 0.32f))
			.OnClicked_Lambda([this, Id]()
			{
				SelectedBusiness = Id;
				bNeedsRebuild = true;
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(FText::FromString(S(B.name))).Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
			]
		];
	}
	return Row;
}

// ---------------------------------------------------------------------------------------
// Briefing
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildBriefing()
{
	gp::World* W = Sim();
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Morning briefing")));
	TSharedRef<SVerticalBox> Lines = Column();
	for (const std::string& Line : W->briefing)
	{
		Add(Lines, Para(S(Line)));
	}
	Add(Box, Panel(Lines), 8.f);
	if (W->playerBusinesses().empty())
	{
		Add(Box, Button(TEXT("Plan your first business"), [this]() { SelectedBusiness = -2; Go(EGrandPlanScreen::Business); }));
	}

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
			Labels.Add(FString::Printf(TEXT("%d"), H));
		}
		TSharedRef<SVerticalBox> Card = Column();
		Add(Card, Text(S(B.name) + TEXT(": yesterday hour by hour"), 12, true));
		Add(Card, SNew(SGrandPlanBarChart).Values(Served).Labels(Labels).Title(TEXT("Customers served by hour")).Height(110.f));
		Add(Card, SNew(SGrandPlanBarChart).Values(Lost).Labels(Labels).Title(TEXT("Customers lost to queues by hour")).Height(90.f));
		Add(Box, Panel(Card), 8.f);
	}

	TSharedRef<SVerticalBox> Achievements = Column();
	Add(Achievements, Text(TEXT("Achievements"), 12, true));
	for (const gp::Achievement& A : W->achievements)
	{
		const bool bDone = A.unlocked >= 0;
		Add(Achievements, Text((bDone ? TEXT("[x] ") : TEXT("[ ] ")) + S(A.name) + (bDone ? TEXT("  ") + S(gp::isoDay(A.unlocked)) : FString()), 10, false,
			bDone ? ColGood : ColDim), 1.f);
	}
	Add(Box, Panel(Achievements), 8.f);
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
	Add(Box, Heading(W->player.firstBusinessUsed ? TEXT("Plan a new business") : TEXT("Plan your first business (free)")));
	if (!W->playerBusinesses().empty())
	{
		Add(Box, Button(TEXT("Back to my businesses"), [this]() { SelectedBusiness = gp::kNoId; bNeedsRebuild = true; }));
	}

	// 1. Type
	TSharedRef<SVerticalBox> Types = Column();
	Add(Types, Text(TEXT("1. What kind of business?"), 12, true));
	for (int32 T = 0; T < static_cast<int32>(D.types.size()); ++T)
	{
		const gp::BusinessTypeDef& Def = D.types[static_cast<size_t>(T)];
		const FString Label = FString::Printf(TEXT("%s%s: typical sales %s a year, typical startup %s, bank risk tier %c"),
			T == PlanType ? TEXT("> ") : TEXT(""), *S(Def.name), *MS(gp::toCents(Def.typicalRevenue)), *MS(gp::toCents(Def.startupCost)), Def.riskTier);
		Add(Types, Button(Label, [this, T]() { PlanType = T; PlanSpace = gp::kNoId; bNeedsRebuild = true; }));
	}
	Add(Box, Panel(Types), 8.f);
	PlanType = FMath::Clamp(PlanType, 0, static_cast<int32>(D.types.size()) - 1);
	const gp::BusinessTypeDef& Type = D.types[static_cast<size_t>(PlanType)];

	// 2. District
	TSharedRef<SVerticalBox> Districts = Column();
	Add(Districts, Text(TEXT("2. Where? Busy districts have more customers, more rivals and higher rent."), 12, true));
	TSharedRef<SGridPanel> DGrid = SNew(SGridPanel);
	int32 Row = 0;
	Cell(DGrid, 0, Row, Text(TEXT("District"), 10, true, ColDim));
	Cell(DGrid, 1, Row, Text(TEXT("Residents"), 10, true, ColDim));
	Cell(DGrid, 2, Row, Text(TEXT("Jobs"), 10, true, ColDim));
	Cell(DGrid, 3, Row, Text(TEXT("Rent"), 10, true, ColDim));
	Cell(DGrid, 4, Row, Text(TEXT("Rivals"), 10, true, ColDim));
	Cell(DGrid, 5, Row, Text(TEXT("Free spaces"), 10, true, ColDim));
	for (int32 Di = 0; Di < static_cast<int32>(D.districts.size()); ++Di)
	{
		const gp::DistrictDef& Dist = D.districts[static_cast<size_t>(Di)];
		int32 Rivals = 0;
		for (const gp::Business& B : W->businesses)
		{
			Rivals += (B.type == PlanType && B.district == Di && B.state == gp::BizState::Open) ? 1 : 0;
		}
		int32 FreeSpaces = 0;
		for (const gp::Id Sid : W->vacantSpaces(Type.spaceType))
		{
			FreeSpaces += W->spaces[static_cast<size_t>(Sid)].district == Di ? 1 : 0;
		}
		++Row;
		Cell(DGrid, 0, Row, Button((Di == PlanDistrict ? TEXT("> ") : TEXT("")) + S(Dist.name), [this, Di]() { PlanDistrict = Di; PlanSpace = gp::kNoId; bNeedsRebuild = true; }, FreeSpaces > 0));
		Cell(DGrid, 1, Row, Text(Num(Dist.residents)));
		Cell(DGrid, 2, Row, Text(Num(Dist.jobs)));
		Cell(DGrid, 3, Row, Text(FString::Printf(TEXT("x%.1f"), Dist.rentMult)));
		Cell(DGrid, 4, Row, Text(FString::Printf(TEXT("%d"), Rivals)));
		Cell(DGrid, 5, Row, Text(FString::Printf(TEXT("%d"), FreeSpaces)));
	}
	Add(Districts, DGrid);
	Add(Box, Panel(Districts), 8.f);

	// 3. Space
	if (PlanDistrict >= 0)
	{
		TSharedRef<SVerticalBox> Spaces = Column();
		Add(Spaces, Text(TEXT("3. Which space? Rent is triple net plus common-area charges."), 12, true));
		for (const gp::Id Sid : W->vacantSpaces(Type.spaceType))
		{
			const gp::Space& Sp = W->spaces[static_cast<size_t>(Sid)];
			if (Sp.district != PlanDistrict)
			{
				continue;
			}
			const gp::Money Monthly = gp::toCents((Sp.rentPerSqftYear + D.economy.camPerSqftYear) * Sp.sqft / 12.0);
			const FString Label = FString::Printf(TEXT("%s%.0f sq ft, %s a month, landlord %s"), Sid == PlanSpace ? TEXT("> ") : TEXT(""), Sp.sqft, *MS(Monthly),
				*S(W->landlords[static_cast<size_t>(Sp.landlord)].name));
			Add(Spaces, Button(Label, [this, Sid]() { PlanSpace = Sid; bNeedsRebuild = true; }));
		}
		Add(Box, Panel(Spaces), 8.f);
	}

	// 4. Kit and cost
	if (PlanSpace != gp::kNoId)
	{
		TSharedRef<SVerticalBox> Kit = Column();
		Add(Kit, Text(TEXT("4. Equipment quality. Better kits raise quality and capacity, and premium prices need them."), 12, true));
		for (const gp::KitTierDef& K : Type.kits)
		{
			const int32 Tier = K.tier;
			Add(Kit, Button(FString::Printf(TEXT("%s%s kit: %s, quality %.0f, %d stations"), Tier == PlanTier ? TEXT("> ") : TEXT(""), *S(K.name),
				*MS(gp::toCents(K.cost)), K.quality * 100.0, K.points), [this, Tier]() { PlanTier = Tier; bNeedsRebuild = true; }));
		}
		const gp::LaunchCost Cost = W->launchCost(PlanType, PlanSpace, PlanTier);
		Add(Kit, Para(FString::Printf(TEXT("Cash needed to launch: %s (deposit %s, kit %s, permits %s, first stock %s, insurance %s). Keep a few months of working capital on top."),
			*MS(Cost.total()), *MS(Cost.deposit), *MS(Cost.kit), *MS(Cost.permits), *MS(Cost.firstStock), *MS(Cost.insurance)), ColWarn));
		TSharedRef<SHorizontalBox> NameRow = SNew(SHorizontalBox);
		AddRow(NameRow, Text(TEXT("Name")));
		AddRow(NameRow, Input(TEXT("plan_name"), TEXT("My ") + S(Type.name), 260.f));
		AddRow(NameRow, Button(TEXT("Plan this business ") + TimeCost(W->player.firstBusinessUsed ? "start_business" : "start_first_business"), [this]()
		{
			gp::World* Wn = Sim();
			const gp::CommandResult R = Wn->startBusiness(PlanType, PlanSpace, PlanTier, std::string(TCHAR_TO_UTF8(*InputValue(TEXT("plan_name")))));
			if (R.ok)
			{
				SelectedBusiness = R.createdId;
				PlanSpace = gp::kNoId;
			}
			Run(R);
		}));
		Add(Kit, NameRow);
		Add(Box, Panel(Kit), 8.f);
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
	TSharedRef<SHorizontalBox> Header = SNew(SHorizontalBox);
	AddRow(Header, BuildBusinessPicker());
	AddRow(Header, Button(TEXT("+ Plan another business"), [this]() { SelectedBusiness = -2; bNeedsRebuild = true; }));
	Add(Box, Header);
	Add(Box, Heading(S(B->name)));
	Add(Box, Text(FString::Printf(TEXT("%s in %s. %s. Cash %s. Store quality %.0f, service %.0f."), *S(Type.name),
		*S(D.districts[static_cast<size_t>(B->district)].name), *S(gp::bizStateName(B->state)), *M(B->ledger.cash()),
		W->storeQuality(*B) * 100.0, B->service * 100.0), 11, false, ColDim));

	if (B->state == gp::BizState::Planning)
	{
		const gp::LaunchCost Cost = W->launchCost(B->type, B->space, B->kitTier);
		TSharedRef<SVerticalBox> Plan = Column();
		Add(Plan, Text(TEXT("Next step: financing"), 12, true));
		Add(Plan, Para(FString::Printf(TEXT("Launching needs %s in the business account; it has %s. Apply for a loan on the Banking screen (the bank decides at midnight), or invest your own money."),
			*MS(Cost.total()), *MS(B->ledger.cash()))));
		Add(Plan, Button(TEXT("Go to Banking"), [this]() { Go(EGrandPlanScreen::Banking); }));
		Add(Plan, Button(TEXT("Sign the lease and order the kit ") + TimeCost("launch_business"), [this, Id]() { Run(Sim()->launchBusiness(Id)); },
			B->ledger.cash() >= Cost.total()));
		Add(Box, Panel(Plan), 8.f);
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
		Add(Box, Panel(Para(FString::Printf(TEXT("Fit-out in progress, kit installed on %s.%s Hire staff now so someone is on shift when you open."),
			*S(gp::formatDay(B->readyDay)), *Pending), ColWarn)), 8.f);
	}

	// Yesterday
	if (!B->history.empty())
	{
		const gp::DayStats& Last = B->history.back();
		Add(Box, Panel(Para(FString::Printf(TEXT("%s: sales %s from %.0f customers, %.0f turned away by queues, %s lost to stockouts. Profit %s."),
			*S(gp::formatDay(Last.day)), *M(Last.revenue), Last.served, Last.lostCapacity, *M(Last.lostStockRevenue), *M(Last.profit)))), 8.f);
	}

	// Opening hours
	{
		TSharedRef<SVerticalBox> Hours = Column();
		Add(Hours, Text(TEXT("Opening hours ") + TimeCost("set_hours") + TEXT(" per change. Set open = close to stay closed."), 12, true));
		TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
		for (int32 Wd = 0; Wd < gp::kDaysPerWeek; ++Wd)
		{
			const FString OpenKey = FString::Printf(TEXT("open_%d_%d"), Id, Wd);
			const FString CloseKey = FString::Printf(TEXT("close_%d_%d"), Id, Wd);
			Cell(Grid, 0, Wd, Text(S(gp::weekdayName(Wd))));
			Cell(Grid, 1, Wd, Input(OpenKey, FString::FromInt(B->openHour[static_cast<size_t>(Wd)]), 50.f));
			Cell(Grid, 2, Wd, Input(CloseKey, FString::FromInt(B->closeHour[static_cast<size_t>(Wd)]), 50.f));
			Cell(Grid, 3, Wd, Button(TEXT("Set"), [this, Id, Wd, OpenKey, CloseKey]()
			{
				Run(Sim()->setHours(Id, Wd, static_cast<int>(InputNumber(OpenKey)), static_cast<int>(InputNumber(CloseKey))));
				Inputs.Remove(OpenKey);
				Inputs.Remove(CloseKey);
			}));
		}
		Add(Hours, Grid);
		Add(Box, Panel(Hours), 8.f);
	}

	// Owner's shift
	if (B->state == gp::BizState::Open || B->state == gp::BizState::Setup)
	{
		TSharedRef<SVerticalBox> Shift = Column();
		Add(Shift, Text(TEXT("Work a shift yourself today"), 12, true));
		if (B->ownerShiftStart >= 0)
		{
			Add(Shift, Para(FString::Printf(TEXT("You are on tonight's roster from %s to %s."), *HourText(B->ownerShiftStart), *HourText(B->ownerShiftEnd)), ColGood));
		}
		else
		{
			const FString StartKey = FString::Printf(TEXT("owner_start_%d"), Id);
			const FString EndKey = FString::Printf(TEXT("owner_end_%d"), Id);
			TSharedRef<SHorizontalBox> Row2 = SNew(SHorizontalBox);
			AddRow(Row2, Text(TEXT("From")));
			AddRow(Row2, Input(StartKey, FString::FromInt(B->openHour[static_cast<size_t>(gp::weekdayOf(W->today()))]), 50.f));
			AddRow(Row2, Text(TEXT("to")));
			AddRow(Row2, Input(EndKey, FString::FromInt(FMath::Min(24, B->openHour[static_cast<size_t>(gp::weekdayOf(W->today()))] + 8)), 50.f));
			AddRow(Row2, Button(TEXT("Work this shift (costs those hours)"), [this, Id, StartKey, EndKey]()
			{
				Run(Sim()->workShift(Id, static_cast<int>(InputNumber(StartKey)), static_cast<int>(InputNumber(EndKey))));
			}));
			Add(Shift, Row2);
		}
		Add(Box, Panel(Shift), 8.f);
	}

	// Books
	{
		TSharedRef<SVerticalBox> Books = Column();
		Add(Books, Text(TEXT("Weekly books and payroll (due Sunday night)"), 12, true));
		if (B->accountingService)
		{
			Add(Books, Para(FString::Printf(TEXT("An accounting firm does them for %s a week."), *MS(gp::toCents(D.economy.accountingServiceWeekly)))));
			Add(Books, Button(TEXT("Cancel the accounting service ") + TimeCost("accounting_service"), [this, Id]() { Run(Sim()->setAccountingService(Id, false)); }));
		}
		else
		{
			Add(Books, Para(B->booksDone ? FString(TEXT("Done for this week.")) : FString(TEXT("Not done yet this week. Late books mean a fee and unhappy staff.")),
				B->booksDone ? ColGood : ColWarn));
			TSharedRef<SHorizontalBox> Row2 = SNew(SHorizontalBox);
			AddRow(Row2, Button(TEXT("Do them ") + TimeCost("do_books", bUseAssistant), [this, Id]() { Run(Sim()->doBooks(Id, bUseAssistant)); }, !B->booksDone));
			AddRow(Row2, Button(FString::Printf(TEXT("Hire an accounting firm (%s/week) "), *MS(gp::toCents(D.economy.accountingServiceWeekly))) + TimeCost("accounting_service"),
				[this, Id]() { Run(Sim()->setAccountingService(Id, true)); }));
			Add(Books, Row2);
		}
		Add(Box, Panel(Books), 8.f);
	}

	// Permits
	{
		TSharedRef<SVerticalBox> Permits = Column();
		Add(Permits, Text(TEXT("Permits"), 12, true));
		for (int32 Slot = 0; Slot < static_cast<int32>(B->permits.size()); ++Slot)
		{
			const gp::PermitState& P = B->permits[static_cast<size_t>(Slot)];
			const gp::PermitDef& Def = D.permits[static_cast<size_t>(P.permit)];
			const int32 DaysLeft = P.expires - W->today();
			TSharedRef<SHorizontalBox> Row2 = SNew(SHorizontalBox);
			AddRow(Row2, Text(S(Def.name), 11, false, P.pending ? ColWarn : (DaysLeft <= 14 ? ColBad : ColText)));
			AddRow(Row2, Text(P.pending ? FString::Printf(TEXT("pending, ready %s"), *S(gp::formatDay(P.readyDay)))
				: FString::Printf(TEXT("valid until %s"), *S(gp::formatDay(P.expires))), 10, false, ColDim));
			AddRow(Row2, Button(FString::Printf(TEXT("Renew (%s) "), *MS(gp::toCents(Def.cost))) + TimeCost("renew_permit", bUseAssistant),
				[this, Id, Slot]() { Run(Sim()->renewPermit(Id, Slot, bUseAssistant)); }, !P.pending && DaysLeft <= 60));
			Add(Permits, Row2);
		}
		Add(Box, Panel(Permits), 8.f);
	}

	// Supplier
	{
		TSharedRef<SVerticalBox> Sup = Column();
		Add(Sup, Text(TEXT("Supplier ") + TimeCost("choose_supplier", bUseAssistant) + TEXT(" to review offers and switch"), 12, true));
		for (int32 Si = 0; Si < static_cast<int32>(D.suppliers.size()); ++Si)
		{
			const gp::SupplierDef& Def = D.suppliers[static_cast<size_t>(Si)];
			if (Def.typeId != Type.id)
			{
				continue;
			}
			const bool bCurrent = B->supplier == Si;
			TSharedRef<SHorizontalBox> Row2 = SNew(SHorizontalBox);
			AddRow(Row2, Text(FString::Printf(TEXT("%s%s: prices x%.2f, quality %.0f, %d-day delivery, %.0f%% on time"), bCurrent ? TEXT("> ") : TEXT(""),
				*S(Def.name), Def.priceMult, Def.quality * 100.0, Def.leadDays, Def.reliability * 100.0), 11, false, bCurrent ? ColAccent : ColText));
			AddRow(Row2, Button(TEXT("Use"), [this, Id, Si]() { Run(Sim()->chooseSupplier(Id, Si, false, bUseAssistant)); }, !(bCurrent && !B->exclusive)));
			AddRow(Row2, Button(FString::Printf(TEXT("Exclusive deal (-%.0f%% cost, less choice)"), Def.exclusiveDiscount * 100.0),
				[this, Id, Si]() { Run(Sim()->chooseSupplier(Id, Si, true, bUseAssistant)); }, !(bCurrent && B->exclusive)));
			Add(Sup, Row2);
		}
		Add(Box, Panel(Sup), 8.f);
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
	const gp::BusinessTypeDef& Type = W->data.types[static_cast<size_t>(B->type)];
	const gp::SupplierDef& Sup = W->data.suppliers[static_cast<size_t>(B->supplier)];
	const gp::Id Id = B->id;
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, BuildBusinessPicker());
	Add(Box, Heading(S(B->name) + TEXT(": products and stock")));
	Add(Box, Para(FString::Printf(TEXT("Price changes cost %s each and apply from today. Stock reorders run automatically at midnight when stock plus orders falls to the reorder point. Deliveries from %s take %d days."),
		*TimeCost("set_price"), *S(Sup.name), Sup.leadDays), ColDim, 10));

	TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	const TCHAR* Headers[] = {TEXT("Product"), TEXT("Cost"), TEXT("Price"), TEXT(""), TEXT("Market avg"), TEXT("Margin"), TEXT("Stock"), TEXT("On order"),
		TEXT("Reorder at"), TEXT("Order up to"), TEXT(""), TEXT("Order now"), TEXT("")};
	for (int32 C = 0; C < static_cast<int32>(UE_ARRAY_COUNT(Headers)); ++C)
	{
		Cell(Grid, C, 0, Text(Headers[C], 10, true, ColDim));
	}
	for (int32 P = 0; P < static_cast<int32>(Type.products.size()); ++P)
	{
		const gp::ProductDef& Def = Type.products[static_cast<size_t>(P)];
		const gp::ProductState& State = B->products[static_cast<size_t>(P)];
		const double Cost = Def.unitCost * Sup.priceMult * (B->exclusive ? 1.0 - Sup.exclusiveDiscount : 1.0);
		const double Margin = State.price > 0 ? 1.0 - Cost / State.price : 0.0;
		const int32 R = P + 1;
		const FString PriceKey = FString::Printf(TEXT("price_%d_%d"), Id, P);
		Cell(Grid, 0, R, Text(S(Def.name)));
		Cell(Grid, 1, R, Text(TEXT("$") + Dollars(Cost), 11, false, ColDim));
		Cell(Grid, 2, R, Input(PriceKey, Dollars(State.price), 70.f));
		Cell(Grid, 3, R, Button(TEXT("Set"), [this, Id, P, PriceKey]() { Run(Sim()->setPrice(Id, P, InputNumber(PriceKey))); Inputs.Remove(PriceKey); }));
		Cell(Grid, 4, R, Text(TEXT("$") + Dollars(W->marketPrice(B->type, P)), 11, false, ColDim));
		Cell(Grid, 5, R, Text(Pct(Margin), 11, false, Margin < 0.2 ? ColBad : ColText));
		if (Def.stocked)
		{
			const FString PointKey = FString::Printf(TEXT("rp_%d_%d"), Id, P);
			const FString UpKey = FString::Printf(TEXT("up_%d_%d"), Id, P);
			const FString OrderKey = FString::Printf(TEXT("ord_%d_%d"), Id, P);
			Cell(Grid, 6, R, Text(Num(State.stock())));
			Cell(Grid, 7, R, Text(Num(State.onOrder), 11, false, ColDim));
			Cell(Grid, 8, R, Input(PointKey, Num(State.reorderPoint), 60.f));
			Cell(Grid, 9, R, Input(UpKey, Num(State.orderUpTo), 60.f));
			Cell(Grid, 10, R, Button(TEXT("Save rule"), [this, Id, P, PointKey, UpKey]()
			{
				Run(Sim()->setReorderRule(Id, P, InputNumber(PointKey), InputNumber(UpKey)));
				Inputs.Remove(PointKey);
				Inputs.Remove(UpKey);
			}));
			Cell(Grid, 11, R, Input(OrderKey, TEXT("0"), 60.f));
			Cell(Grid, 12, R, Button(TEXT("Order ") + TimeCost("order_stock", bUseAssistant), [this, Id, P, OrderKey]()
			{
				Run(Sim()->orderStock(Id, P, InputNumber(OrderKey), bUseAssistant));
				Inputs.Remove(OrderKey);
			}));
		}
		else
		{
			Cell(Grid, 6, R, Text(TEXT("service"), 10, false, ColDim));
		}
	}
	Add(Box, Panel(Grid), 8.f);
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
	Add(Box, Heading(S(B->name) + TEXT(": staff")));

	int32 Scheduled = 0;
	for (const gp::Id Pid : B->staff)
	{
		for (const gp::Shift& Sh : W->people[static_cast<size_t>(Pid)].shifts)
		{
			Scheduled += Sh.works() ? 1 : 0;
		}
	}
	Add(Box, Para(FString::Printf(TEXT("Expected demand needs about %d shifts a week; %d are scheduled. Shifts are typed as start-end hours, for example 9-17, or - for a day off."),
		W->shiftsNeeded(*B), Scheduled), ColDim, 10));
	TSharedRef<SHorizontalBox> Actions = SNew(SHorizontalBox);
	AddRow(Actions, Button(FString::Printf(TEXT("Post a job: %s "), *S(D.roles[static_cast<size_t>(CoreRole)].name)) + TimeCost("post_job", bUseAssistant),
		[this, Id, CoreRole]() { Run(Sim()->postJob(Id, CoreRole, bUseAssistant)); }));
	AddRow(Actions, Button(TEXT("Post a job: assistant ") + TimeCost("post_job", bUseAssistant),
		[this, Id, AssistantRole]() { Run(Sim()->postJob(Id, AssistantRole, bUseAssistant)); }));
	AddRow(Actions, Button(TEXT("Build the schedule for me ") + TimeCost("auto_schedule", bUseAssistant), [this, Id]() { Run(Sim()->autoSchedule(Id, bUseAssistant)); }));
	Add(Box, Actions);

	// Team
	TSharedRef<SGridPanel> Team = SNew(SGridPanel);
	const TCHAR* Headers[] = {TEXT("Name"), TEXT("Role"), TEXT("Skill"), TEXT("Wage $/h"), TEXT(""), TEXT("Morale"), TEXT("Fatigue"), TEXT("Loyalty"),
		TEXT("Mon"), TEXT("Tue"), TEXT("Wed"), TEXT("Thu"), TEXT("Fri"), TEXT("Sat"), TEXT("Sun"), TEXT(""), TEXT("")};
	for (int32 C = 0; C < static_cast<int32>(UE_ARRAY_COUNT(Headers)); ++C)
	{
		Cell(Team, C, 0, Text(Headers[C], 10, true, ColDim));
	}
	int32 Row = 0;
	for (const gp::Id Pid : B->staff)
	{
		const gp::Employee& E = W->people[static_cast<size_t>(Pid)];
		++Row;
		const FString WageKey = FString::Printf(TEXT("wage_%d"), Pid);
		Cell(Team, 0, Row, Text(S(E.name) + (E.specialist ? TEXT(" *") : TEXT(""))));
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
				Cell(Team, 8 + Wd, Row, Input(Key, ShiftText(E.shifts[static_cast<size_t>(Wd)]), 48.f));
			}
		}
		if (E.role != AssistantRole)
		{
			Cell(Team, 15, Row, Button(TEXT("Save shifts"), [this, Pid, ShiftKeys]()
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
		Cell(Team, 16, Row, Button(TEXT("Let go ") + TimeCost("fire"), [this, Pid]() { Run(Sim()->fire(Pid)); }));
	}
	if (Row == 0)
	{
		Cell(Team, 0, 1, Text(TEXT("Nobody yet."), 11, false, ColDim));
	}
	Add(Box, Panel(Team), 8.f);

	// Candidates
	TSharedRef<SVerticalBox> CandBox = Column();
	Add(CandBox, Text(TEXT("Candidates"), 12, true));
	TSharedRef<SGridPanel> Cands = SNew(SGridPanel);
	const TCHAR* CandHeaders[] = {TEXT("Name"), TEXT("Role"), TEXT("Skill (what you know)"), TEXT("Asks $/h"), TEXT(""), TEXT("Offer $/h"), TEXT("")};
	for (int32 C = 0; C < static_cast<int32>(UE_ARRAY_COUNT(CandHeaders)); ++C)
	{
		Cell(Cands, C, 0, Text(CandHeaders[C], 10, true, ColDim));
	}
	Row = 0;
	for (const gp::Id Pid : B->candidates)
	{
		const gp::Employee& E = W->people[static_cast<size_t>(Pid)];
		++Row;
		const FString OfferKey = FString::Printf(TEXT("offer_%d"), Pid);
		Cell(Cands, 0, Row, Text(S(E.name) + (E.specialist ? TEXT(" (specialist)") : TEXT(""))));
		Cell(Cands, 1, Row, Text(S(D.roles[static_cast<size_t>(E.role)].name), 10, false, ColDim));
		Cell(Cands, 2, Row, Text(FString::Printf(TEXT("%.0f-%.0f"), E.shownLo * 100.0, E.shownHi * 100.0)));
		Cell(Cands, 3, Row, Text(Dollars(E.expectedWage)));
		Cell(Cands, 4, Row, Button(TEXT("Interview ") + TimeCost("interview", bUseAssistant), [this, Pid]() { Run(Sim()->interview(Pid, bUseAssistant)); }));
		Cell(Cands, 5, Row, Input(OfferKey, Dollars(E.expectedWage), 60.f));
		Cell(Cands, 6, Row, Button(TEXT("Hire ") + TimeCost("hire"), [this, Id, Pid, OfferKey]() { Run(Sim()->hire(Id, Pid, InputNumber(OfferKey))); }));
	}
	if (Row == 0)
	{
		Cell(Cands, 0, 1, Text(TEXT("Post a job; people apply overnight."), 11, false, ColDim));
	}
	Add(CandBox, Cands);
	Add(Box, Panel(CandBox), 8.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Finance
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildFinance()
{
	gp::Business* B = Selected();
	if (!B)
	{
		return BuildNoBusiness();
	}
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, BuildBusinessPicker());
	Add(Box, Heading(S(B->name) + TEXT(": finance")));

	auto Sum = [B](int32 Days, gp::Money gp::DayStats::*Field)
	{
		gp::Money Total = 0;
		const int32 N = static_cast<int32>(B->history.size());
		for (int32 I = FMath::Max(0, N - Days); I < N; ++I)
		{
			Total += B->history[static_cast<size_t>(I)].*Field;
		}
		return Total;
	};
	TSharedRef<SGridPanel> Pl = SNew(SGridPanel);
	const TCHAR* Cols[] = {TEXT(""), TEXT("Yesterday"), TEXT("Last 7 days"), TEXT("Last 30 days")};
	for (int32 C = 0; C < 4; ++C)
	{
		Cell(Pl, C, 0, Text(Cols[C], 10, true, ColDim));
	}
	struct FLine { const TCHAR* Name; gp::Money gp::DayStats::*Field; };
	const FLine Lines[] = {{TEXT("Sales"), &gp::DayStats::revenue}, {TEXT("Cost of goods"), &gp::DayStats::cogs}, {TEXT("Wages"), &gp::DayStats::wages},
		{TEXT("Rent"), &gp::DayStats::rent}, {TEXT("Other costs"), &gp::DayStats::otherCosts}, {TEXT("Profit"), &gp::DayStats::profit}};
	int32 Row = 0;
	for (const FLine& L : Lines)
	{
		++Row;
		Cell(Pl, 0, Row, Text(L.Name, 11, Row == 6));
		const int32 Spans[] = {1, 7, 30};
		for (int32 C = 0; C < 3; ++C)
		{
			const gp::Money V = Sum(Spans[C], L.Field);
			Cell(Pl, C + 1, Row, Text(M(V), 11, Row == 6, Row == 6 ? (V >= 0 ? ColGood : ColBad) : ColText));
		}
	}
	Add(Box, Panel(Pl), 8.f);

	const gp::Ledger& Lg = B->ledger;
	TSharedRef<SGridPanel> Bs = SNew(SGridPanel);
	struct FItem { const TCHAR* Name; gp::Money Value; };
	const FItem Items[] = {
		{TEXT("Cash"), Lg.balance(gp::Account::Cash)},
		{TEXT("Inventory"), Lg.balance(gp::Account::Inventory)},
		{TEXT("Equipment, net"), Lg.balance(gp::Account::Equipment) - Lg.balance(gp::Account::AccumulatedDepreciation)},
		{TEXT("Deposits"), Lg.balance(gp::Account::Deposits)},
		{TEXT("Loans"), Lg.balance(gp::Account::LoansPayable)},
		{TEXT("Wages owed"), Lg.balance(gp::Account::WagesPayable)},
		{TEXT("Sales tax owed"), Lg.balance(gp::Account::SalesTaxPayable)},
		{TEXT("Owner equity paid in"), Lg.balance(gp::Account::OwnerEquity)},
		{TEXT("Profit since opening"), Lg.lifetimeProfit()}};
	Row = 0;
	for (const FItem& Item : Items)
	{
		Cell(Bs, 0, Row, Text(Item.Name));
		Cell(Bs, 1, Row, Text(M(Item.Value)));
		++Row;
	}
	Add(Box, Panel(Bs), 8.f);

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
	Add(Box, SNew(SGrandPlanBarChart).Values(Revenue).Labels(Labels).Title(TEXT("Daily sales, last 30 days")), 8.f);
	Add(Box, SNew(SGrandPlanBarChart).Values(Profit).Labels(Labels).Title(TEXT("Daily profit (rent and taxes land on their due dates)")), 8.f);

	TSharedRef<SVerticalBox> Journal = Column();
	Add(Journal, Text(TEXT("Ledger, latest entries"), 12, true));
	int32 Shown = 0;
	for (auto It = Lg.journal().rbegin(); It != Lg.journal().rend() && Shown < 30; ++It, ++Shown)
	{
		gp::Money CashMove = 0;
		for (const gp::JournalLine& Line : It->lines)
		{
			if (Line.account == gp::Account::Cash)
			{
				CashMove += Line.amount;
			}
		}
		Add(Journal, Text(FString::Printf(TEXT("%s  %s  %s"), *S(gp::isoDay(It->day)), *S(It->memo), CashMove != 0 ? *(TEXT("cash ") + M(CashMove)) : TEXT("")), 10, false, ColDim), 1.f);
	}
	Add(Box, Panel(Journal), 8.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Banking and personal finances
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildBanking()
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Banking and you")));
	Add(Box, Panel(Para(FString::Printf(TEXT("Personal account %s. Credit score %d. Personal credit line: %s available. Reputation %.0f."),
		*M(W->personalCash()), W->player.creditScore, *MS(W->creditAvailable(W->player.creditLine)), W->player.reputation * 100.0))));

	// Loans
	TSharedRef<SVerticalBox> LoanBox = Column();
	Add(LoanBox, Text(TEXT("Your loans"), 12, true));
	TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	const TCHAR* Headers[] = {TEXT("Lender"), TEXT("Borrower"), TEXT("Kind"), TEXT("Owed"), TEXT("Rate"), TEXT("Payment"), TEXT("Next due"), TEXT("Repay"), TEXT("")};
	for (int32 C = 0; C < static_cast<int32>(UE_ARRAY_COUNT(Headers)); ++C)
	{
		Cell(Grid, C, 0, Text(Headers[C], 10, true, ColDim));
	}
	int32 Row = 0;
	for (const gp::Loan& L : W->loans)
	{
		const gp::Business* Borrower = W->findBusiness(L.borrowerBusiness);
		const bool bMine = L.borrowerBusiness == gp::kNoId || (Borrower && Borrower->playerOwned);
		if (!bMine || L.closed || (L.creditLine && L.limit == 0))
		{
			continue;
		}
		++Row;
		const gp::Id LoanId = L.id;
		const FString Key = FString::Printf(TEXT("repay_%d"), LoanId);
		Cell(Grid, 0, Row, Text(S(D.banks[static_cast<size_t>(L.bank)].name)));
		Cell(Grid, 1, Row, Text(Borrower ? S(Borrower->name) : FString(TEXT("You")), 10, false, ColDim));
		Cell(Grid, 2, Row, Text(L.creditLine ? FString::Printf(TEXT("Credit line %s"), *MS(L.limit)) : FString(TEXT("Term loan")), 10));
		Cell(Grid, 3, Row, Text(M(L.balance)));
		Cell(Grid, 4, Row, Text(FString::Printf(TEXT("%.2f%%"), L.rate * 100.0)));
		Cell(Grid, 5, Row, Text(L.creditLine ? FString(TEXT("-")) : M(L.payment)));
		Cell(Grid, 6, Row, Text(L.creditLine ? FString(TEXT("-")) : S(gp::isoDay(L.nextDue)), 10, false, ColDim));
		Cell(Grid, 7, Row, Input(Key, TEXT("0"), 80.f));
		Cell(Grid, 8, Row, Button(TEXT("Repay ") + TimeCost("repay_loan"), [this, LoanId, Key]() { Run(Sim()->repayLoan(LoanId, gp::toCents(InputNumber(Key)))); Inputs.Remove(Key); }));
	}
	Add(LoanBox, Grid);
	Add(Box, Panel(LoanBox), 8.f);

	// Apply
	TSharedRef<SVerticalBox> Apply = Column();
	Add(Apply, Text(TEXT("Apply for financing ") + TimeCost("apply_loan", bUseAssistant) + TEXT(". Banks decide at midnight."), 12, true));
	const int32 Bank = FMath::Clamp(static_cast<int32>(InputNumber(TEXT("bank"))), 0, static_cast<int32>(D.banks.size()) - 1);
	TSharedRef<SHorizontalBox> BankRow = SNew(SHorizontalBox);
	AddRow(BankRow, Text(TEXT("Bank")));
	for (int32 Bi = 0; Bi < static_cast<int32>(D.banks.size()); ++Bi)
	{
		AddRow(BankRow, Button((Bi == Bank ? TEXT("> ") : TEXT("")) + S(D.banks[static_cast<size_t>(Bi)].name), [this, Bi]() { Inputs.Add(TEXT("bank"), FString::FromInt(Bi)); bNeedsRebuild = true; }));
	}
	Add(Apply, BankRow);

	const std::vector<gp::Id> Owned = W->playerBusinesses();
	gp::Id Borrower = static_cast<gp::Id>(Inputs.Contains(TEXT("borrower")) ? InputNumber(TEXT("borrower")) : (Owned.empty() ? -1 : Owned.front()));
	TSharedRef<SHorizontalBox> WhoRow = SNew(SHorizontalBox);
	AddRow(WhoRow, Text(TEXT("Borrower")));
	AddRow(WhoRow, Button((Borrower == gp::kNoId ? TEXT("> ") : TEXT("")) + FString(TEXT("You personally")), [this]() { Inputs.Add(TEXT("borrower"), TEXT("-1")); bNeedsRebuild = true; }));
	for (const gp::Id Bid : Owned)
	{
		AddRow(WhoRow, Button((Bid == Borrower ? TEXT("> ") : TEXT("")) + S(W->businesses[static_cast<size_t>(Bid)].name),
			[this, Bid]() { Inputs.Add(TEXT("borrower"), FString::FromInt(Bid)); bNeedsRebuild = true; }));
	}
	Add(Apply, WhoRow);

	const bool bLine = InputValue(TEXT("line")) == TEXT("1");
	TSharedRef<SHorizontalBox> AmountRow = SNew(SHorizontalBox);
	AddRow(AmountRow, Text(TEXT("Amount $")));
	AddRow(AmountRow, Input(TEXT("amount"), TEXT("90000"), 100.f));
	AddRow(AmountRow, Text(TEXT("Months")));
	AddRow(AmountRow, Input(TEXT("term"), TEXT("84"), 50.f));
	AddRow(AmountRow, Button(bLine ? TEXT("> Credit line") : TEXT("Credit line"), [this, bLine]() { Inputs.Add(TEXT("line"), bLine ? TEXT("0") : TEXT("1")); bNeedsRebuild = true; }));
	AddRow(AmountRow, Button(TEXT("Get a quote"), [this]() { bNeedsRebuild = true; }));
	Add(Apply, AmountRow);

	const gp::Business* BorrowerBiz = W->findBusiness(Borrower);
	const int32 RiskType = BorrowerBiz ? BorrowerBiz->type : 0;
	const gp::LoanQuote Q = W->quoteLoan(Bank, Borrower, gp::toCents(InputNumber(TEXT("amount"))), static_cast<int>(InputNumber(TEXT("term"))), bLine, RiskType);
	Add(Apply, Para(FString::Printf(TEXT("Estimated approval odds %.0f%%, rate %.2f%%%s. Loans to a new business need your personal guarantee."),
		Q.approvalChance * 100.0, Q.rate * 100.0, bLine ? TEXT("") : *FString::Printf(TEXT(", monthly payment %s"), *M(Q.monthlyPayment))), ColWarn));
	Add(Apply, Button(TEXT("Send the application"), [this, Bank, Borrower, bLine, RiskType]()
	{
		Run(Sim()->applyForLoan(Bank, Borrower, gp::toCents(InputNumber(TEXT("amount"))), static_cast<int>(InputNumber(TEXT("term"))), bLine, RiskType));
	}));
	for (const gp::LoanApplication& A : W->applications)
	{
		Add(Apply, Text(FString::Printf(TEXT("Pending: %s at %s, decided tonight."), *MS(A.amount), *S(D.banks[static_cast<size_t>(A.bank)].name)), 10, false, ColDim));
	}
	Add(Box, Panel(Apply), 8.f);

	// Moving money
	if (!Owned.empty())
	{
		TSharedRef<SVerticalBox> Move = Column();
		Add(Move, Text(TEXT("Move money between you and your businesses ") + TimeCost("transfer_cash"), 12, true));
		for (const gp::Id Bid : Owned)
		{
			const FString Key = FString::Printf(TEXT("move_%d"), Bid);
			TSharedRef<SHorizontalBox> MoveRow = SNew(SHorizontalBox);
			AddRow(MoveRow, Text(S(W->businesses[static_cast<size_t>(Bid)].name) + TEXT(" (cash ") + MS(W->businesses[static_cast<size_t>(Bid)].ledger.cash()) + TEXT(")")));
			AddRow(MoveRow, Input(Key, TEXT("0"), 90.f));
			AddRow(MoveRow, Button(TEXT("Invest from you"), [this, Bid, Key]() { Run(Sim()->investInBusiness(Bid, gp::toCents(InputNumber(Key)))); }));
			AddRow(MoveRow, Button(TEXT("Pay yourself"), [this, Bid, Key]() { Run(Sim()->payOwner(Bid, gp::toCents(InputNumber(Key)))); }));
			Add(Move, MoveRow);
		}
		Add(Box, Panel(Move), 8.f);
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
	Add(Box, Heading(S(B->name) + TEXT(": marketing")));

	TSharedRef<SGridPanel> Seg = SNew(SGridPanel);
	Cell(Seg, 0, 0, Text(TEXT("Segment"), 10, true, ColDim));
	Cell(Seg, 1, 0, Text(TEXT("Know you"), 10, true, ColDim));
	Cell(Seg, 2, 0, Text(TEXT("Reputation"), 10, true, ColDim));
	for (int32 Si = 0; Si < static_cast<int32>(D.segments.size()); ++Si)
	{
		Cell(Seg, 0, Si + 1, Text(S(D.segments[static_cast<size_t>(Si)].name)));
		Cell(Seg, 1, Si + 1, Text(Pct(B->awareness[static_cast<size_t>(Si)])));
		Cell(Seg, 2, Si + 1, Text(Pct(B->reputation[static_cast<size_t>(Si)])));
	}
	Add(Box, Panel(Seg), 8.f);

	TSharedRef<SVerticalBox> Ads = Column();
	Add(Ads, Text(TEXT("Advertising ") + TimeCost("ad_campaign", bUseAssistant) + TEXT(". Awareness fades without it."), 12, true));
	for (int32 Ci = 0; Ci < static_cast<int32>(D.adChannels.size()); ++Ci)
	{
		const gp::AdChannelDef& Ch = D.adChannels[static_cast<size_t>(Ci)];
		const FString SpendKey = FString::Printf(TEXT("ad_spend_%d"), Ci);
		const FString DaysKey = FString::Printf(TEXT("ad_days_%d"), Ci);
		FString Best;
		double BestAffinity = -1.0;
		for (int32 Si = 0; Si < static_cast<int32>(D.segments.size()); ++Si)
		{
			if (Ch.segmentAffinity[static_cast<size_t>(Si)] > BestAffinity)
			{
				BestAffinity = Ch.segmentAffinity[static_cast<size_t>(Si)];
				Best = S(D.segments[static_cast<size_t>(Si)].name);
			}
		}
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		AddRow(Row, SNew(SBox).WidthOverride(260.f)[Text(FString::Printf(TEXT("%s (from %s/day, best for %s)"), *S(Ch.name), *MS(gp::toCents(Ch.minPerDay)), *Best))]);
		AddRow(Row, Text(TEXT("$/day")));
		AddRow(Row, Input(SpendKey, Num(Ch.minPerDay), 60.f));
		AddRow(Row, Text(TEXT("days")));
		AddRow(Row, Input(DaysKey, TEXT("14"), 40.f));
		AddRow(Row, Button(TEXT("Launch"), [this, Id, Ci, SpendKey, DaysKey]()
		{
			Run(Sim()->startAdCampaign(Id, Ci, InputNumber(SpendKey), static_cast<int>(InputNumber(DaysKey)), bUseAssistant));
		}));
		Add(Ads, Row);
	}
	for (const gp::AdCampaign& Ad : B->ads)
	{
		Add(Ads, Text(FString::Printf(TEXT("Running: %s, %s a day until %s"), *S(D.adChannels[static_cast<size_t>(Ad.channel)].name), *MS(Ad.perDay),
			*S(gp::formatDay(Ad.endDay))), 10, false, ColGood));
	}
	Add(Box, Panel(Ads), 8.f);

	TSharedRef<SVerticalBox> Reviews = Column();
	Add(Reviews, Text(TEXT("Latest reviews"), 12, true));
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
	Add(Box, Panel(Reviews), 8.f);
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
	Add(Box, Heading(TEXT("City of Calder")));

	double MaxPeople = 1.0;
	for (const gp::DistrictDef& Dist : D.districts)
	{
		MaxPeople = FMath::Max(MaxPeople, Dist.residents + Dist.jobs);
	}
	TArray<FGrandPlanMapDistrict> Districts;
	for (const gp::DistrictDef& Dist : D.districts)
	{
		FGrandPlanMapDistrict Md;
		Md.X = static_cast<float>(Dist.x);
		Md.Y = static_cast<float>(Dist.y);
		Md.Name = S(Dist.name);
		Md.Density = static_cast<float>((Dist.residents + Dist.jobs) / MaxPeople);
		Md.Rent = static_cast<float>(Dist.rentMult);
		Districts.Add(Md);
	}
	const FLinearColor TypeColors[] = {FLinearColor(0.95f, 0.55f, 0.75f), FLinearColor(0.85f, 0.65f, 0.35f), FLinearColor(0.45f, 0.80f, 0.65f),
		FLinearColor(0.6f, 0.6f, 0.95f)};
	TArray<FGrandPlanMapMarker> Markers;
	TArray<int32> PerDistrict;
	PerDistrict.Init(0, static_cast<int32>(D.districts.size()));
	for (const gp::Business& B : W->businesses)
	{
		if (B.state == gp::BizState::Bankrupt)
		{
			continue;
		}
		const gp::DistrictDef& Dist = D.districts[static_cast<size_t>(B.district)];
		const int32 Slot = PerDistrict[B.district]++;
		FGrandPlanMapMarker Mk;
		Mk.X = static_cast<float>(Dist.x) - 0.35f + 0.1f * static_cast<float>(Slot % 8);
		Mk.Y = static_cast<float>(Dist.y) + 0.05f + 0.1f * static_cast<float>(Slot / 8);
		Mk.Color = TypeColors[B.type % UE_ARRAY_COUNT(TypeColors)];
		Mk.bHighlight = B.playerOwned;
		Markers.Add(Mk);
	}
	Add(Box, SNew(SBox).HeightOverride(420.f)[SNew(SGrandPlanCityMap).Districts(Districts).Markers(Markers)], 8.f);
	TSharedRef<SHorizontalBox> Legend = SNew(SHorizontalBox);
	for (int32 T = 0; T < static_cast<int32>(D.types.size()); ++T)
	{
		AddRow(Legend, Text(TEXT("# ") + S(D.types[static_cast<size_t>(T)].name), 10, true, TypeColors[T % UE_ARRAY_COUNT(TypeColors)]), 16.f);
	}
	AddRow(Legend, Text(TEXT("Large marker with a white edge: yours"), 10, false, ColDim));
	Add(Box, Legend);

	TSharedRef<SVerticalBox> Sale = Column();
	Add(Sale, Text(TEXT("Businesses for sale (comes with staff, stock, lease and any debts) ") + TimeCost("buy_business"), 12, true));
	TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	const TCHAR* Headers[] = {TEXT("Name"), TEXT("Type"), TEXT("District"), TEXT("Sales, last 30 days"), TEXT("Asking"), TEXT("")};
	for (int32 C = 0; C < static_cast<int32>(UE_ARRAY_COUNT(Headers)); ++C)
	{
		Cell(Grid, C, 0, Text(Headers[C], 10, true, ColDim));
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
	Add(Sale, Para(TEXT("Buying uses your personal account. Borrow personally on the Banking screen first."), ColDim, 10));
	Add(Box, Panel(Sale), 8.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Inbox and news
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildInbox()
{
	gp::World* W = Sim();
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Inbox")));
	int32 Shown = 0;
	for (auto It = W->inbox.rbegin(); It != W->inbox.rend() && Shown < 60; ++It, ++Shown)
	{
		const gp::InboxItem& Item = *It;
		TSharedRef<SVerticalBox> Card = Column();
		Add(Card, Text(S(Item.title), 12, true, Item.resolved ? ColText : ColWarn));
		Add(Card, Para(S(Item.body), ColDim, 10));
		if (!Item.options.empty())
		{
			if (Item.resolved)
			{
				Add(Card, Text(TEXT("Decided: ") + S(Item.options[static_cast<size_t>(FMath::Max(0, Item.choice))]), 10, false, ColGood));
			}
			else
			{
				TSharedRef<SHorizontalBox> Options = SNew(SHorizontalBox);
				for (int32 O = 0; O < static_cast<int32>(Item.options.size()); ++O)
				{
					const gp::Id ItemId = Item.id;
					AddRow(Options, Button(S(Item.options[static_cast<size_t>(O)]), [this, ItemId, O]() { Run(Sim()->answerInbox(ItemId, O)); }));
				}
				AddRow(Options, Text(FString::Printf(TEXT("If you do not answer by %s's midnight run: %s"), *S(gp::formatDay(Item.deadline)),
					*S(Item.options[static_cast<size_t>(Item.defaultOption)])), 10, false, ColDim));
				Add(Card, Options);
			}
		}
		Add(Card, Text(S(gp::formatDay(Item.day)), 9, false, ColDim));
		Add(Box, Panel(Card), 6.f);
	}
	if (Shown == 0)
	{
		Add(Box, Para(TEXT("Your inbox is empty."), ColDim));
	}
	return Box;
}

TSharedRef<SWidget> SGrandPlanRoot::BuildNews()
{
	gp::World* W = Sim();
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("News feed")));
	int32 Shown = 0;
	for (auto It = W->news.rbegin(); It != W->news.rend() && Shown < 100; ++It, ++Shown)
	{
		Add(Box, Para(FString::Printf(TEXT("%s  [%s]  %s"), *S(gp::isoDay(It->day)), *S(It->category), *S(It->text)), ColText, 10), 2.f);
	}
	return Panel(Box);
}

// ---------------------------------------------------------------------------------------
// Development controls
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildDev()
{
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Dev controls (not in shipping builds)")));
	Add(Box, Para(TEXT("Running midnight early moves the world ahead of the real calendar. The real clock then waits until the calendar catches up before it runs the next midnight."), ColDim, 10));
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	AddRow(Row, Button(TEXT("Run midnight now"), [this]() { if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get()) Sub->DevRunMidnights(1); }));
	AddRow(Row, Button(TEXT("Fast-forward 7 days"), [this]() { if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get()) Sub->DevRunMidnights(7); }));
	AddRow(Row, Button(TEXT("Fast-forward 30 days"), [this]() { if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get()) Sub->DevRunMidnights(30); }));
	AddRow(Row, Button(TEXT("Save now"), [this]() { if (UGrandPlanSimSubsystem* Sub = SimSubsystem.Get()) Sub->SaveNow(); }));
	Add(Box, Row);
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
