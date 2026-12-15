// The city screens: industries at a glance, the business directory with scouting, and the
// economy with its leading indicators.
#include "UI/SGrandPlanRoot.h"

#include "GrandPlanSimSubsystem.h"
#include "UI/GrandPlanStyle.h"
#include "UI/GrandPlanWidgets.h"
#include "UI/SGrandPlanCharts.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"

#include <algorithm>
#include <vector>

using namespace GPUI;

namespace GPWorld
{
	FLinearColor TrendColor(double Change)
	{
		return Change > 0.02 ? GPStyle::Good : (Change < -0.02 ? GPStyle::Bad : GPStyle::Muted);
	}

	FString PriceLevel(double Index)
	{
		if (Index < 0.93) return TEXT("$ budget");
		if (Index < 1.07) return TEXT("$$ market");
		return TEXT("$$$ premium");
	}

	FString Age(int32 Days)
	{
		if (Days < 60) return FString::Printf(TEXT("%d days"), Days);
		if (Days < 730) return FString::Printf(TEXT("%d months"), Days / 30);
		return FString::Printf(TEXT("%d years"), Days / 365);
	}

	FString RatingText(double Rating, int32 Count)
	{
		return Count > 0 ? FString::Printf(TEXT("%.1f / 5  (%d)"), Rating, Count) : FString(TEXT("no reviews"));
	}
}

using namespace GPWorld;

// ---------------------------------------------------------------------------------------
// Industries
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildMarket()
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Industries"), TEXT("Every industry in Calder: how many businesses, how they are selling, and how crowded each market is.")), 4.f);

	std::vector<gp::IndustryStats> All;
	gp::Money Total = 0;
	gp::Money TotalPrev = 0;
	int32 Open = 0;
	int32 Opened = 0;
	int32 Closed = 0;
	int32 Employees = 0;
	for (int32 T = 0; T < static_cast<int32>(D.types.size()); ++T)
	{
		All.push_back(W->industryStats(T));
		Total += All.back().revenue30;
		TotalPrev += All.back().revenuePrev30;
		Open += All.back().open;
		Opened += All.back().opened90;
		Closed += All.back().closed90;
		Employees += All.back().employees;
	}
	const double Growth = TotalPrev > 0 ? static_cast<double>(Total) / static_cast<double>(TotalPrev) - 1.0 : 0.0;
	TArray<TSharedRef<SWidget>> Tiles;
	Tiles.Add(Tile(TEXT("Businesses trading"), FString::FromInt(Open), FString::Printf(TEXT("%d opened, %d closed in 90 days"), Opened, Closed)));
	Tiles.Add(Tile(TEXT("City sales, 30 days"), MS(Total), SignedPct(Growth) + TEXT(" vs the 30 days before"), TrendColor(Growth)));
	Tiles.Add(Tile(TEXT("People employed"), FString::FromInt(Employees), TEXT("in the simulated businesses")));
	Tiles.Add(Tile(TEXT("Consumer spending"), SignedPct(W->macro.spending - 1.0), TEXT("vs a normal year"), GPStyle::Muted, TrendColor(W->macro.spending - 1.0)));
	Add(Box, TileRow(Tiles), 12.f);

	TSharedRef<SGridPanel> Grid = SNew(SGridPanel).FillColumn(0, 1.f);
	HeaderRow(Grid, {TEXT("Industry"), TEXT("Open"), TEXT("New / closed (90d)"), TEXT("Sales per business"), TEXT("30-day trend"), TEXT("Prices"),
		TEXT("Rating"), TEXT("For sale"), TEXT("Follows economy"), TEXT("Your share"), TEXT("")});
	int32 RowIndex = 0;
	for (const gp::IndustryStats& St : All)
	{
		++RowIndex;
		const gp::BusinessTypeDef& Def = D.types[static_cast<size_t>(St.type)];
		const double Trend = St.revenuePrev30 > 0 ? static_cast<double>(St.revenue30) / static_cast<double>(St.revenuePrev30) - 1.0 : 0.0;
		const double Typical = Def.typicalRevenue / 365.0;
		TSharedRef<SHorizontalBox> NameCell = HBox();
		NameCell->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
		[
			SNew(SGrandPlanTypeIcon).TypeId(S(Def.id)).Size(26.f).Color(GPStyle::TypeColor(St.type))
		];
		NameCell->AddSlot().AutoWidth().VAlign(VAlign_Center)[TextLabel(S(Def.name), 11, true, FLinearColor::White)];
		Cell(Grid, 0, RowIndex, NameCell);
		Cell(Grid, 1, RowIndex, TextLabel(FString::FromInt(St.open)));
		Cell(Grid, 2, RowIndex, TextLabel(FString::Printf(TEXT("+%d / -%d"), St.opened90, St.closed90), 11, false,
			St.closed90 > St.opened90 ? GPStyle::Warn : GPStyle::Text));
		Cell(Grid, 3, RowIndex, TextLabel(FString::Printf(TEXT("%s/day"), *MS(gp::toCents(St.avgDailyRevenue))), 11, false,
			St.avgDailyRevenue >= Typical ? GPStyle::Text : GPStyle::Warn));
		Cell(Grid, 4, RowIndex, TextLabel(SignedPct(Trend), 11, true, TrendColor(Trend)));
		Cell(Grid, 5, RowIndex, TextLabel(PriceLevel(St.priceIndex), 10, false, GPStyle::Muted));
		Cell(Grid, 6, RowIndex, TextLabel(St.rating > 0 ? FString::Printf(TEXT("%.1f"), St.rating) : FString(TEXT("-"))));
		Cell(Grid, 7, RowIndex, St.forSale > 0 ? Pill(FString::Printf(TEXT("%d"), St.forSale), GPStyle::Warn) : TextLabel(TEXT("-"), 11, false, GPStyle::Faint));
		Cell(Grid, 8, RowIndex, TextLabel(Def.cyclicality >= 1.1 ? FString(TEXT("strongly")) : (Def.cyclicality <= 0.5 ? FString(TEXT("barely")) : FString(TEXT("somewhat"))),
			10, false, GPStyle::Muted));
		Cell(Grid, 9, RowIndex, TextLabel(St.playerShare > 0 ? Pct1(St.playerShare) : FString(TEXT("-")), 11, St.playerShare > 0,
			St.playerShare > 0 ? GPStyle::Accent : GPStyle::Faint));
		const int32 Type = St.type;
		Cell(Grid, 10, RowIndex, Btn(TEXT("Businesses"), [this, Type]()
		{
			DirType = Type;
			DirOpen = gp::kNoId;
			Go(EGrandPlanScreen::Directory);
		}, GPStyle::EButton::Ghost));
	}
	Add(Box, Panel(Grid, TEXT("By industry"), TEXT("sales per business per day over the last 30 days")), 10.f);

	// Sales by industry as bars, so the size of each market is visible at a glance.
	TArray<float> Values;
	TArray<FString> Labels;
	for (const gp::IndustryStats& St : All)
	{
		Values.Add(static_cast<float>(gp::toDollars(St.revenue30)));
		Labels.Add(S(D.types[static_cast<size_t>(St.type)].name));
	}
	Add(Box, SNew(SGrandPlanBarChart).Values(Values).Labels(Labels).Title(TEXT("Market size: sales over the last 30 days")).ValuePrefix(TEXT("$")).Height(200.f), 10.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Business directory
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildDirectory()
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Business directory"),
		TEXT("Every business in the city. Sales figures are word on the street, within about 25%. Scout one to see it as a customer would: crowd, staff, service, prices and hours.")), 4.f);

	// Filters
	TSharedRef<SVerticalBox> Filters = Column();
	TSharedRef<SWrapBox> TypeChips = SNew(SWrapBox).UseAllottedSize(true);
	TypeChips->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))
	[
		Btn(TEXT("All industries"), [this]() { DirType = -1; bNeedsRebuild = true; }, DirType < 0 ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)
	];
	for (int32 T = 0; T < static_cast<int32>(D.types.size()); ++T)
	{
		TypeChips->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))
		[
			Btn(S(D.types[static_cast<size_t>(T)].name), [this, T]() { DirType = T; bNeedsRebuild = true; }, DirType == T ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)
		];
	}
	Add(Filters, TypeChips, 0.f);
	TSharedRef<SWrapBox> DistrictChips = SNew(SWrapBox).UseAllottedSize(true);
	DistrictChips->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))
	[
		Btn(TEXT("All districts"), [this]() { DirDistrict = -1; bNeedsRebuild = true; }, DirDistrict < 0 ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)
	];
	for (int32 Di = 0; Di < static_cast<int32>(D.districts.size()); ++Di)
	{
		DistrictChips->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))
		[
			Btn(S(D.districts[static_cast<size_t>(Di)].name), [this, Di]() { DirDistrict = Di; bNeedsRebuild = true; },
				DirDistrict == Di ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)
		];
	}
	Add(Filters, DistrictChips, 4.f);
	TSharedRef<SHorizontalBox> SortRow = HBox();
	AddRow(SortRow, Caption(TEXT("Sort by")), 10.f);
	const TCHAR* SortNames[] = {TEXT("Sales"), TEXT("Rating"), TEXT("Newest"), TEXT("Name")};
	for (int32 I = 0; I < 4; ++I)
	{
		AddRow(SortRow, Btn(SortNames[I], [this, I]() { DirSort = I; bNeedsRebuild = true; }, DirSort == I ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip), 6.f);
	}
	AddRow(SortRow, Btn(TEXT("For sale only"), [this]() { bDirForSaleOnly = !bDirForSaleOnly; bNeedsRebuild = true; },
		bDirForSaleOnly ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip), 0.f);
	Add(Filters, SortRow, 6.f);
	Add(Box, Panel(Filters), 10.f);

	// Rows
	struct FEntry
	{
		const gp::Business* B;
		gp::PublicCard Card_;
	};
	std::vector<FEntry> Entries;
	for (const gp::Business& B : W->businesses)
	{
		if (B.state == gp::BizState::Planning || B.state == gp::BizState::Bankrupt)
		{
			continue;
		}
		if ((DirType >= 0 && B.type != DirType) || (DirDistrict >= 0 && B.district != DirDistrict) || (bDirForSaleOnly && B.askingPrice <= 0))
		{
			continue;
		}
		Entries.push_back(FEntry{&B, W->publicCard(B)});
	}
	const int32 Sort = DirSort;
	std::sort(Entries.begin(), Entries.end(), [Sort](const FEntry& A, const FEntry& B)
	{
		switch (Sort)
		{
		case 1: return A.Card_.rating > B.Card_.rating;
		case 2: return A.Card_.ageDays < B.Card_.ageDays;
		case 3: return A.B->name < B.B->name;
		default: return A.Card_.estRevenue30 > B.Card_.estRevenue30;
		}
	});

	// Rows are independent boxes with fixed column widths (the name fills the rest),
	// so a scout report opening under a row can never move the columns.
	static const float ColW[9] = {0.f, 120.f, 70.f, 50.f, 80.f, 110.f, 150.f, 160.f, 140.f};
	TSharedRef<SVerticalBox> Grid = Column();
	TSharedPtr<SHorizontalBox> Cur;
	auto DCell = [&Cur](int32 Col, int32, const TSharedRef<SWidget>& Widget)
	{
		const FMargin Pad(10.f, 6.f);
		if (Col == 0)
		{
			Cur->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(Pad)[Widget];
			return;
		}
		Cur->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Pad)[SNew(SBox).WidthOverride(ColW[Col])[Widget]];
	};
	auto FinishRow = [&Cur, &Grid](int32 Row, bool bHeader)
	{
		const bool bStripe = !bHeader && Row % 2 == 0;
		Grid->AddSlot().AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(GPStyle::Brush(bHeader ? GPStyle::EBrush::White : (bStripe ? GPStyle::EBrush::RowOdd : GPStyle::EBrush::White)))
			.BorderBackgroundColor(bHeader ? GPStyle::Surface2 : (bStripe ? FLinearColor::White : FLinearColor(0.f, 0.f, 0.f, 0.f)))
			.Padding(0.f)
			[
				Cur.ToSharedRef()
			]
		];
	};
	{
		const TCHAR* Heads[9] = {TEXT("Business"), TEXT("District"), TEXT("Age"), TEXT("Staff"), TEXT("Prices"), TEXT("Rating"), TEXT("Sales, 30 days (est.)"), TEXT("Status"), TEXT("")};
		Cur = HBox();
		for (int32 C = 0; C < 9; ++C)
		{
			DCell(C, 0, Caption(Heads[C]));
		}
		FinishRow(0, true);
	}
	int32 RowIndex = 0;
	const int32 Limit = 80;
	for (const FEntry& E : Entries)
	{
		if (RowIndex >= Limit)
		{
			break;
		}
		++RowIndex;
		Cur = HBox();
		const gp::Business& B = *E.B;
		const gp::Id Bid = B.id;
		TSharedRef<SVerticalBox> NameText = Column();
		NameText->AddSlot().AutoHeight()[TextLabel(S(B.name), 11, true, B.playerOwned ? GPStyle::Accent : FLinearColor::White)];
		NameText->AddSlot().AutoHeight()[TextLabel(S(D.types[static_cast<size_t>(B.type)].name), 9, false, GPStyle::TypeColor(B.type))];
		TSharedRef<SHorizontalBox> NameCell = HBox();
		NameCell->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
		[
			SNew(SGrandPlanTypeIcon).TypeId(S(D.types[static_cast<size_t>(B.type)].id)).Size(28.f).Color(GPStyle::TypeColor(B.type))
		];
		NameCell->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[NameText];
		DCell(0, RowIndex, NameCell);
		DCell(1, RowIndex, TextLabel(S(D.districts[static_cast<size_t>(B.district)].name), 10, false, GPStyle::Muted));
		DCell(2, RowIndex, TextLabel(Age(E.Card_.ageDays), 10, false, GPStyle::Muted));
		DCell(3, RowIndex, TextLabel(FString::FromInt(E.Card_.staff)));
		DCell(4, RowIndex, TextLabel(PriceLevel(E.Card_.priceIndex), 10, false, GPStyle::Muted));
		DCell(5, RowIndex, TextLabel(RatingText(E.Card_.rating, E.Card_.reviews), 10, false,
			E.Card_.rating >= 4.0 ? GPStyle::Good : (E.Card_.rating > 0 && E.Card_.rating < 3.0 ? GPStyle::Bad : GPStyle::Text)));
		DCell(6, RowIndex, TextLabel(B.state == gp::BizState::Setup ? FString(TEXT("-")) : TEXT("~") + MS(E.Card_.estRevenue30)));
		TSharedRef<SWidget> Status = B.playerOwned ? Pill(TEXT("Yours"), GPStyle::Accent)
			: (B.state == gp::BizState::Setup ? Pill(TEXT("Opening soon"), GPStyle::Warn)
				: (B.askingPrice > 0 ? Pill(TEXT("For sale ") + MS(B.askingPrice), GPStyle::Warn) : Pill(TEXT("Open"), GPStyle::Good)));
		DCell(7, RowIndex, Status);
		const gp::ScoutReport* Report = W->scoutReport(Bid);
		const bool bOpenRow = DirOpen == Bid;
		DCell(8, RowIndex, B.playerOwned ? TextLabel(TEXT("")) : Btn(Report ? (bOpenRow ? TEXT("Hide") : TEXT("Report")) : TEXT("Scout ") + TimeCost("scout_business", bUseAssistant),
			[this, Bid]()
			{
				gp::World* Wn = Sim();
				if (!Wn->scoutReport(Bid))
				{
					const gp::CommandResult R = Wn->scoutBusiness(Bid, bUseAssistant);
					Run(R);
					if (!R.ok)
					{
						return;
					}
					DirOpen = Bid;
				}
				else
				{
					DirOpen = DirOpen == Bid ? gp::kNoId : Bid;
				}
				bNeedsRebuild = true;
			}, Report ? GPStyle::EButton::Ghost : GPStyle::EButton::Secondary));
		FinishRow(RowIndex, false);
		if (bOpenRow && Report)
		{
			Grid->AddSlot().AutoHeight().Padding(FMargin(10.f, 4.f, 10.f, 10.f))[BuildScoutReport(B, *Report)];
		}
	}
	if (Entries.empty())
	{
		Grid->AddSlot().AutoHeight().Padding(FMargin(10.f, 8.f))[TextLabel(TEXT("No business matches these filters."), 11, false, GPStyle::Muted)];
	}
	const FString Hint = Entries.size() > static_cast<size_t>(Limit) ? FString::Printf(TEXT("showing %d of %d"), Limit, static_cast<int32>(Entries.size()))
																		: FString::Printf(TEXT("%d businesses"), static_cast<int32>(Entries.size()));
	Add(Box, Panel(Grid, TEXT("Businesses"), Hint), 10.f);
	return Box;
}

TSharedRef<SWidget> SGrandPlanRoot::BuildScoutReport(const gp::Business& B, const gp::ScoutReport& Report) const
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	const gp::BusinessTypeDef& T = D.types[static_cast<size_t>(B.type)];
	const int32 DaysOld = W->today() - Report.day;
	auto Word = [](double V, const TCHAR* Low, const TCHAR* Mid, const TCHAR* High) { return FString(V < 0.4 ? Low : (V < 0.7 ? Mid : High)); };
	TArray<TSharedRef<SWidget>> Tiles;
	Tiles.Add(Tile(FString::Printf(TEXT("Customers at %s"), *HourText(Report.visitHour)), FString::Printf(TEXT("~%.0f an hour"), Report.customersPerHour),
		Report.gaveUp > 0.05 ? FString::Printf(TEXT("%s gave up in the queue"), *Pct(Report.gaveUp)) : FString(TEXT("no one left the queue")),
		Report.gaveUp > 0.05 ? GPStyle::Warn : GPStyle::Muted));
	Tiles.Add(Tile(TEXT("Staff on the floor"), FString::FromInt(Report.staffSeen), Report.hiring ? FString(TEXT("help-wanted sign in the window")) : FString()));
	Tiles.Add(Tile(TEXT("Service"), Word(Report.serviceSeen, TEXT("Slow, careless"), TEXT("Fine"), TEXT("Sharp and friendly")), TEXT("your impression")));
	Tiles.Add(Tile(TEXT("Place and products"), Word(Report.qualitySeen, TEXT("Tired"), TEXT("Decent"), TEXT("Impressive")),
		Report.kitTier >= 3 ? FString(TEXT("premium equipment")) : (Report.kitTier <= 1 ? FString(TEXT("basic equipment")) : FString(TEXT("standard equipment")))));
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, TileRow(Tiles), 0.f);

	// Prices on the board, next to the city average.
	TSharedRef<SGridPanel> Prices = SNew(SGridPanel);
	HeaderRow(Prices, {TEXT("On the menu"), TEXT("Their price"), TEXT("City average"), TEXT("")});
	int32 Row = 0;
	for (int32 P = 0; P < static_cast<int32>(Report.prices.size()) && P < static_cast<int32>(T.products.size()); ++P)
	{
		const double Theirs = Report.prices[static_cast<size_t>(P)];
		const double Avg = W->marketPrice(B.type, P);
		const double Diff = Avg > 0 ? Theirs / Avg - 1.0 : 0.0;
		++Row;
		Cell(Prices, 0, Row, TextLabel(S(T.products[static_cast<size_t>(P)].name), 10));
		Cell(Prices, 1, Row, TextLabel(FString::Printf(TEXT("$%.2f"), Theirs), 10, true));
		Cell(Prices, 2, Row, TextLabel(FString::Printf(TEXT("$%.2f"), Avg), 10, false, GPStyle::Muted));
		Cell(Prices, 3, Row, TextLabel(FMath::Abs(Diff) < 0.02 ? FString(TEXT("about average")) : SignedPct(Diff), 10, false,
			Diff > 0.02 ? GPStyle::Warn : (Diff < -0.02 ? GPStyle::Good : GPStyle::Muted)));
	}
	Add(Box, Prices, 10.f);
	const int32 Wd = gp::weekdayOf(W->today());
	Add(Box, HintPara(FString::Printf(TEXT("Open %s to %s today. Visited %s%s. You only see what a customer sees: their books stay private."),
		*HourText(Report.openHour[static_cast<size_t>(Wd)]), *HourText(Report.closeHour[static_cast<size_t>(Wd)]), *S(gp::formatDay(Report.day)),
		DaysOld > 0 ? *FString::Printf(TEXT(" (%d days ago)"), DaysOld) : TEXT(" (today)"))), 8.f);
	if (B.askingPrice > 0)
	{
		Add(Box, Para(FString::Printf(TEXT("The owner is asking %s. Buy it from the City map screen."), *MS(B.askingPrice)), GPStyle::Warn, 10), 4.f);
	}
	return SNew(SBorder).BorderImage(GPStyle::Brush(GPStyle::EBrush::Raised)).Padding(FMargin(12.f))[Box];
}

// ---------------------------------------------------------------------------------------
// Economy
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildEconomy()
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, Heading(TEXT("Economy"),
		TEXT("Calder's economy moves in a slow cycle. Consumer confidence turns about three months before spending, so watch it to see what is coming.")), 4.f);

	const std::vector<gp::MacroPoint>& H = W->macroHistory;
	const gp::MacroPoint Prev = H.size() >= 2 ? H[H.size() - 2] : (H.empty() ? gp::MacroPoint{} : H.back());
	TArray<TSharedRef<SWidget>> Tiles;
	Tiles.Add(Tile(TEXT("Consumer confidence"), FString::Printf(TEXT("%.1f"), W->macro.confidence),
		FString::Printf(TEXT("%+.1f since last month"), W->macro.confidence - Prev.confidence), TrendColor((W->macro.confidence - Prev.confidence) / 100.0),
		W->macro.confidence >= 100.0 ? GPStyle::Good : GPStyle::Warn));
	Tiles.Add(Tile(TEXT("Consumer spending"), SignedPct(W->macro.spending - 1.0), TEXT("vs a normal year"), GPStyle::Muted, TrendColor(W->macro.spending - 1.0)));
	Tiles.Add(Tile(TEXT("Unemployment"), Pct1(W->macro.unemployment), TEXT("lags the cycle")));
	Tiles.Add(Tile(TEXT("Prime rate"), Pct1(W->macro.primeRate), TEXT("central bank meets every 6 weeks")));
	Add(Box, TileRow(Tiles), 12.f);

	// Where we are in the cycle, in words, and what it means for an owner.
	{
		const double Trend = W->macro.confidence - Prev.confidence;
		const bool bHigh = W->macro.confidence >= 100.0;
		const FString Phase = Trend >= 0 ? (bHigh ? TEXT("Expansion") : TEXT("Recovery")) : (bHigh ? TEXT("Cooling") : TEXT("Slowdown"));
		const FString Means = Trend >= 0 ? (bHigh ? TEXT("Spending is strong and still rising. A good time to open or expand, if you can staff it.")
												  : TEXT("Confidence is turning up before spending does. Early movers get the cheap rents."))
										 : (bHigh ? TEXT("Still busy, but confidence is slipping. Spending follows in a few months: keep cash, go easy on new debt.")
												  : TEXT("Spending is weak. Luxuries suffer most; bargains and necessities hold up. Rivals may sell cheap."));
		const float Clock = Trend >= 0 ? (bHigh ? 0.125f : 0.875f) : (bHigh ? 0.375f : 0.625f);
		TSharedRef<SHorizontalBox> Row = HBox();
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 16.f, 0.f))
		[
			SNew(SGrandPlanDonut).Size(84.f).Fraction(Clock).Center(Phase.Left(4)).Color(Trend >= 0 ? GPStyle::Good : GPStyle::Warn)
		];
		TSharedRef<SVerticalBox> Words = Column();
		Add(Words, TextLabel(Phase, 18, true, FLinearColor::White), 0.f);
		Add(Words, Para(Means, GPStyle::Text, 11), 4.f);
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Words];
		Add(Box, Panel(Row, TEXT("Where we are in the cycle"), TEXT("a read of the indicators, not a forecast")), 8.f);
	}

	// The city's economy by sector, and your slice of it.
	{
		TMap<FString, double> BySector;
		double City = 0.0;
		int32 OpenN = 0, Opened = 0, Closed = 0, Staff = 0;
		for (int32 T = 0; T < static_cast<int32>(D.types.size()); ++T)
		{
			const gp::IndustryStats St = W->industryStats(T);
			BySector.FindOrAdd(S(D.types[static_cast<size_t>(T)].sector)) += gp::toDollars(St.revenue30);
			City += gp::toDollars(St.revenue30);
			OpenN += St.open;
			Opened += St.opened90;
			Closed += St.closed90;
			Staff += St.employees;
		}
		double Mine = 0.0;
		for (const gp::Id Id : W->playerBusinesses())
		{
			const gp::Business& Bz = W->businesses[static_cast<size_t>(Id)];
			const int32 N = static_cast<int32>(Bz.history.size());
			for (int32 I = FMath::Max(0, N - 30); I < N; ++I)
			{
				Mine += gp::toDollars(Bz.history[static_cast<size_t>(I)].revenue);
			}
		}
		BySector.ValueSort([](double A, double B) { return A > B; });
		TArray<FString> Labels;
		TArray<float> Values;
		TArray<FString> Texts;
		TArray<FLinearColor> Colors;
		int32 Ci = 0;
		for (const TPair<FString, double>& Pair : BySector)
		{
			Labels.Add(Pair.Key);
			Values.Add(static_cast<float>(Pair.Value));
			Texts.Add(MS(gp::toCents(Pair.Value)));
			Colors.Add(GPStyle::TypeColor(Ci * 3));
			++Ci;
		}
		TSharedRef<SHorizontalBox> Pies = HBox();
		AddFill(Pies, Panel(GPPieWithLegend(Labels, Values, Texts, Colors, MS(gp::toCents(City)), 140.f), TEXT("Sales by sector"), TEXT("last 30 days, all of Calder")));
		TArray<TSharedRef<SWidget>> Pulse;
		Pulse.Add(Tile(TEXT("Businesses open"), FString::FromInt(OpenN), FString::Printf(TEXT("%d opened, %d closed in 90 days"), Opened, Closed)));
		Pulse.Add(Tile(TEXT("People employed"), Num(Staff), TEXT("by the businesses we track")));
		TSharedRef<SVerticalBox> Right = Column();
		Add(Right, TileRow(Pulse), 0.f);
		Add(Right, GPPieWithLegend({TEXT("You"), TEXT("Everyone else")}, {static_cast<float>(Mine), static_cast<float>(FMath::Max(0.0, City - Mine))},
			{MS(gp::toCents(Mine)), MS(gp::toCents(FMath::Max(0.0, City - Mine)))}, {GPStyle::Good, FLinearColor(0.35f, 0.38f, 0.45f, 1.f)},
			City > 0.0 ? FString::Printf(TEXT("%.1f%%"), Mine / City * 100.0) : FString(TEXT("0%")), 100.f), 10.f);
		AddFill(Pies, Panel(Right, TEXT("City pulse"), TEXT("your share of Calder's sales")), 0.f);
		Add(Box, Pies, 8.f);
	}

	Add(Box, Panel(Para(S(W->economyOutlook()), GPStyle::Text, 12), TEXT("Outlook"), TEXT("Calder Business Journal")), 4.f);

	TArray<float> Confidence;
	TArray<float> Spending;
	TArray<float> Unemployment;
	TArray<float> Prime;
	TArray<FString> Labels;
	// Monthly history plus today's values, so the last point always matches the cards above.
	std::vector<gp::MacroPoint> Points = H;
	{
		gp::MacroPoint Now;
		Now.day = W->today();
		Now.confidence = W->macro.confidence;
		Now.spending = W->macro.spending;
		Now.unemployment = W->macro.unemployment;
		Now.primeRate = W->macro.primeRate;
		if (Points.empty() || Points.back().day != Now.day)
		{
			Points.push_back(Now);
		}
		else
		{
			Points.back() = Now;
		}
	}
	for (const gp::MacroPoint& P : Points)
	{
		Confidence.Add(static_cast<float>(P.confidence));
		Spending.Add(static_cast<float>(P.spending * 100.0));
		Unemployment.Add(static_cast<float>(P.unemployment * 100.0));
		Prime.Add(static_cast<float>(P.primeRate * 100.0));
		Labels.Add(S(gp::isoDay(P.day)).Left(7));
	}
	TArray<FGrandPlanSeries> Lead;
	Lead.Add(FGrandPlanSeries{TEXT("Confidence (leads)"), Confidence, GPStyle::Accent});
	Lead.Add(FGrandPlanSeries{TEXT("Spending index, 100 = normal (follows)"), Spending, GPStyle::Good});
	Add(Box, SNew(SGrandPlanLineChart).Series(Lead).Labels(Labels).Title(TEXT("Confidence leads spending")).Height(220.f), 10.f);

	TSharedRef<SHorizontalBox> Charts = HBox();
	TArray<FGrandPlanSeries> Jobs;
	Jobs.Add(FGrandPlanSeries{TEXT("Unemployment"), Unemployment, GPStyle::Warn});
	TArray<FGrandPlanSeries> Rates;
	Rates.Add(FGrandPlanSeries{TEXT("Prime"), Prime, FLinearColor::FromSRGBColor(FColor(170, 130, 255))});
	AddFill(Charts, SNew(SGrandPlanLineChart).Series(Jobs).Labels(Labels).Title(TEXT("Unemployment")).Suffix(TEXT("%")).Height(180.f));
	AddFill(Charts, SNew(SGrandPlanLineChart).Series(Rates).Labels(Labels).Title(TEXT("Prime rate")).Suffix(TEXT("%")).Height(180.f), 0.f);
	Add(Box, Charts, 10.f);

	// How each industry is moving with the economy right now: winners and losers side by side.
	TArray<TPair<double, int32>> Moves;
	for (int32 T = 0; T < static_cast<int32>(D.types.size()); ++T)
	{
		Moves.Add(TPair<double, int32>(W->typeDemandMult(T) - 1.0, T));
	}
	Moves.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key > B.Key; });
	TSharedRef<SHorizontalBox> Grid = HBox();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		TSharedRef<SVerticalBox> Col = Column();
		Add(Col, TextLabel(Side == 0 ? TEXT("Helped most") : TEXT("Hit hardest"), 12, true, Side == 0 ? GPStyle::Good : GPStyle::Bad), 0.f);
		for (int32 K = 0; K < FMath::Min(6, Moves.Num()); ++K)
		{
			const TPair<double, int32>& Mv = Side == 0 ? Moves[K] : Moves[Moves.Num() - 1 - K];
			TSharedRef<SHorizontalBox> Line = HBox();
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))[SNew(SGrandPlanTypeIcon).TypeId(S(D.types[static_cast<size_t>(Mv.Value)].id)).Size(22.f).Color(GPStyle::TypeColor(Mv.Value))];
			Line->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[TextLabel(S(D.types[static_cast<size_t>(Mv.Value)].name), 11, false, FLinearColor::White)];
			Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[TextLabel(SignedPct(Mv.Key), 11, true, TrendColor(Mv.Key))];
			Add(Col, Line, 4.f);
		}
		AddFill(Grid, Panel(Col), Side == 0 ? 10.f : 0.f);
	}
	Add(Box, Panel(Grid, TEXT("Who feels the cycle"), TEXT("luxuries swing more than necessities")), 10.f);
	return Box;
}
