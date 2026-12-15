// Management screens: payments and cash, the bills calendar and cost classes, staff performance
// and development, growth (software, storage, expansions, product lines), deals (valuation,
// investors, selling, buying, merging, franchising) and customer demographics.
#include "UI/SGrandPlanRoot.h"

#include "GrandPlanSimSubsystem.h"
#include "UI/GrandPlanStyle.h"
#include "UI/GrandPlanWidgets.h"
#include "UI/SGrandPlanCharts.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"

#include <algorithm>
#include <vector>

using namespace GPUI;

namespace GPManage
{
	const FLinearColor& MText = GPStyle::Text;
	const FLinearColor& MDim = GPStyle::Muted;
	const FLinearColor& MGood = GPStyle::Good;
	const FLinearColor& MBad = GPStyle::Bad;
	const FLinearColor& MWarn = GPStyle::Warn;

	FLinearColor LevelColor(double V, double Good, double Ok)
	{
		return V >= Good ? GPStyle::Good : (V >= Ok ? GPStyle::Warn : GPStyle::Bad);
	}

	TSharedRef<SWidget> Bar(double Fraction, const FLinearColor& Color, float Width = 90.f)
	{
		return SNew(SGrandPlanMeter).Width(Width).Fraction(static_cast<float>(FMath::Clamp(Fraction, 0.0, 1.0))).Color(Color);
	}

	// A fixed-width cell in a row, so rows line up without a grid.
	void Fixed(const TSharedRef<SHorizontalBox>& Row, float Width, const TSharedRef<SWidget>& Widget)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))[SNew(SBox).WidthOverride(Width)[Widget]];
	}

	FString KindIcon(const std::string& Kind)
	{
		if (Kind == "software") return TEXT("ui_gear");
		if (Kind == "storage") return TEXT("ui_box");
		if (Kind == "expansion") return TEXT("ui_store");
		return TEXT("ui_star");
	}
}

using namespace GPManage;

// ---------------------------------------------------------------------------------------
// Payments and cash (Business overview)
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildCashPanel(const gp::Business& B)
{
	gp::World* W = Sim();
	const gp::Economy& E = W->data.economy;
	const gp::Id BizId = B.id;
	TSharedRef<SVerticalBox> Box = Column();
	const gp::Money Till = B.ledger.raw(gp::Account::CashOnHand);

	TArray<TSharedRef<SWidget>> Tiles;
	Tiles.Add(Tile(TEXT("Cash in the till"), M(Till), Till > gp::toCents(1500.0) ? FString(TEXT("a tempting amount")) : FString(TEXT("not yet banked")),
		Till > gp::toCents(1500.0) ? GPStyle::Warn : GPStyle::Muted));
	Tiles.Add(Tile(TEXT("Last deposit"), B.lastDeposit > 0 ? S(gp::isoDay(B.lastDeposit)) : FString(TEXT("never")),
		B.lastDeposit > 0 ? FString::Printf(TEXT("%d days ago"), W->today() - B.lastDeposit) : FString()));
	Add(Box, TileRow(Tiles), 0.f);

	// Cards
	TSharedRef<SHorizontalBox> CardRow = HBox();
	AddRow(CardRow, Icon(TEXT("ui_card"), 26.f, B.acceptsCards ? GPStyle::Good : GPStyle::Faint), 10.f);
	TSharedRef<SVerticalBox> CardText = Column();
	Add(CardText, Text(B.acceptsCards ? TEXT("Cards accepted") : TEXT("Cash only"), 12, true, FLinearColor::White), 0.f);
	Add(CardText, Text(B.acceptsCards
		? FString::Printf(TEXT("%.1f%% per card sale, %s a month"), E.cardFee * 100.0, *M(gp::toCents(E.cardTerminalMonthly)))
		: FString::Printf(TEXT("about %.0f%% of customers walk out"), E.cardShare * E.cashOnlyLoss * 100.0), 10, false, B.acceptsCards ? MDim : MWarn), 2.f);
	CardRow->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[CardText];
	AddRow(CardRow, B.acceptsCards
		? Btn(TEXT("Go cash only"), [this, BizId]() { Run(Sim()->setCardTerminal(BizId, false)); }, GPStyle::EButton::Ghost)
		: Btn(FString::Printf(TEXT("Get a terminal (%s)"), *M(gp::toCents(E.cardTerminalSetup))), [this, BizId]() { Run(Sim()->setCardTerminal(BizId, true)); }, GPStyle::EButton::Primary), 0.f);
	Add(Box, CardRow, 14.f);

	// Deposits
	Add(Box, Caption(TEXT("Who takes the cash to the bank")), 14.f);
	struct FMode { int32 Mode; const TCHAR* Name; FString Note; };
	const FMode Modes[] = {
		{gp::CashByOwner, TEXT("You"), TimeCost("bank_run") + TEXT(" per trip; cash waits until you go")},
		{gp::CashByStaff, TEXT("Staff, nightly"), TEXT("each night at closing, on staff time")},
		{gp::CashByGuards, TEXT("Armored pickup"), FString::Printf(TEXT("%s a month, Mon and Thu, insured"), *M(gp::toCents(E.armoredMonthly)))},
	};
	TSharedRef<SHorizontalBox> ModeRow = HBox();
	for (const FMode& Mo : Modes)
	{
		const bool bOn = B.cashMode == Mo.Mode;
		const int32 ModeId = Mo.Mode;
		TSharedRef<SVerticalBox> Opt = Column();
		Add(Opt, Btn(Mo.Name, [this, BizId, ModeId]() { Run(Sim()->setCashMode(BizId, ModeId)); }, bOn ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip), 0.f);
		Add(Opt, Text(Mo.Note, 10, false, MDim), 4.f);
		ModeRow->AddSlot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 12.f, 0.f))[Opt];
	}
	Add(Box, ModeRow, 6.f);
	if (B.cashMode == gp::CashByOwner)
	{
		Add(Box, Btn(FString::Printf(TEXT("Take %s to the bank %s"), *M(Till), *TimeCost("bank_run")), [this, BizId]() { Run(Sim()->bankRun(BizId)); },
			GPStyle::EButton::Secondary, Till > 0), 10.f);
	}
	Add(Box, HintPara(TEXT("Cash in the till is not in the bank: it cannot pay bills or loans until someone deposits it. Card sales land in the bank the same day.")), 8.f);
	return Panel(Box, TEXT("Payments and cash"));
}

// ---------------------------------------------------------------------------------------
// Finance: bills calendar and how costs behave
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildBillsCard(const gp::Business& B)
{
	gp::World* W = Sim();
	TSharedRef<SVerticalBox> Box = Column();
	const std::vector<gp::UpcomingBill> Bills = W->upcomingBills(B, 35);
	gp::Money Total = 0;
	for (const gp::UpcomingBill& Bill : Bills)
	{
		Total += Bill.amount;
	}
	const gp::Money Cash = B.ledger.cash();
	TArray<TSharedRef<SWidget>> Tiles;
	Tiles.Add(Tile(TEXT("Bills, next 35 days"), M(Total), FString::Printf(TEXT("%d payments"), static_cast<int32>(Bills.size()))));
	Tiles.Add(Tile(TEXT("Cash in the bank"), M(Cash), Cash >= Total ? FString(TEXT("covers them today")) : FString(TEXT("sales must cover the rest")),
		Cash >= Total ? GPStyle::Good : GPStyle::Warn));
	Add(Box, TileRow(Tiles), 0.f);
	for (const gp::UpcomingBill& Bill : Bills)
	{
		TSharedRef<SHorizontalBox> Row = HBox();
		const FString Glyph = Bill.kind == "rent" ? TEXT("ui_store") : (Bill.kind == "payroll" ? TEXT("ui_people") : (Bill.kind == "tax" ? TEXT("ui_list")
			: (Bill.kind == "loan" ? TEXT("ui_bank") : (Bill.kind == "insurance" ? TEXT("ui_heart") : TEXT("ui_gear")))));
		Fixed(Row, 24.f, Icon(Glyph, 20.f, GPStyle::Accent));
		Fixed(Row, 96.f, Text(S(gp::isoDay(Bill.day)), 10, false, MDim));
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Text(S(Bill.what), 11)];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(120.f).HAlign(HAlign_Right)[Text(M(Bill.amount), 11, true)]];
		Add(Box, Row, 6.f);
	}
	if (Bills.empty())
	{
		Add(Box, Text(TEXT("Nothing due."), 11, false, MDim), 8.f);
	}
	Add(Box, HintPara(TEXT("Payroll is an estimate from current schedules; income tax from profit so far this quarter. Utilities, card fees and stock are paid as they come.")), 8.f);
	return Box;
}

TSharedRef<SWidget> SGrandPlanRoot::BuildCostsCard(const gp::Statement& St)
{
	TSharedRef<SVerticalBox> Box = Column();
	const double Rev = FMath::Max(1.0, gp::toDollars(St.revenue));
	auto Line = [&Box, Rev](const FString& Name, gp::Money V, const FLinearColor& Color, const FString& Note)
	{
		TSharedRef<SHorizontalBox> Row = HBox();
		Fixed(Row, 200.f, TextLabel(Name, 11, true, FLinearColor::White));
		Fixed(Row, 110.f, TextLabel(M(V), 11, false, MText));
		Fixed(Row, 60.f, TextLabel(FString::Printf(TEXT("%.0f%%"), gp::toDollars(V) / Rev * 100.0), 10, false, MDim));
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))[Bar(gp::toDollars(V) / Rev, Color, 140.f)];
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[TextLabel(Note, 10, false, GPStyle::Faint)];
		Add(Box, Row, 6.f);
	};
	{
		// The same split as a pie, so the biggest cost jumps out.
		const TArray<float> Vals = {static_cast<float>(gp::toDollars(St.costOfSales)), static_cast<float>(gp::toDollars(St.people)), static_cast<float>(gp::toDollars(St.selling)),
			static_cast<float>(gp::toDollars(St.admin)), static_cast<float>(gp::toDollars(St.depreciation + St.interest))};
		const TArray<FString> Names = {TEXT("Cost of sales"), TEXT("People"), TEXT("Selling"), TEXT("General and admin"), TEXT("Depreciation and interest")};
		const TArray<FString> Texts = {M(St.costOfSales), M(St.people), M(St.selling), M(St.admin), M(St.depreciation + St.interest)};
		const TArray<FLinearColor> Cols = {GPStyle::Accent, GPStyle::Good, GPStyle::Warn, FLinearColor::FromSRGBColor(FColor(170, 130, 255)), FLinearColor::FromSRGBColor(FColor(90, 200, 230))};
		Add(Box, GPPieWithLegend(Names, Vals, Texts, Cols, TEXT("costs"), 110.f), 0.f);
	}
	Add(Box, Caption(TEXT("By function")), 14.f);
	Line(TEXT("Cost of sales"), St.costOfSales, GPStyle::Accent, TEXT("goods sold and spoiled"));
	Line(TEXT("People"), St.people, GPStyle::Accent, TEXT("wages, payroll tax, benefits"));
	Line(TEXT("Selling"), St.selling, GPStyle::Accent, TEXT("advertising, card fees"));
	Line(TEXT("General and admin"), St.admin, GPStyle::Accent, TEXT("rent, utilities, insurance, permits, services"));
	Line(TEXT("Depreciation and interest"), St.depreciation + St.interest, GPStyle::Accent, TEXT("equipment wearing out, borrowing"));
	Add(Box, Caption(TEXT("By behaviour")), 14.f);
	Line(TEXT("Variable"), St.variable, GPStyle::Warn, TEXT("move with every sale"));
	Line(TEXT("Semi-variable"), St.semiVariable, GPStyle::Warn, TEXT("follow the hours you open"));
	Line(TEXT("Fixed"), St.fixed, GPStyle::Bad, TEXT("due whether anyone comes or not"));
	Line(TEXT("Discretionary"), St.discretionary, GPStyle::Good, TEXT("yours to cut or grow"));
	const double Cm = St.revenue > 0 ? static_cast<double>(St.contribution) / static_cast<double>(St.revenue) : 0.0;
	const double Fixed30 = gp::toDollars(St.fixed + St.semiVariable + St.discretionary);
	TArray<TSharedRef<SWidget>> Tiles;
	Tiles.Add(Tile(TEXT("Contribution margin"), FString::Printf(TEXT("%.0f%%"), Cm * 100.0), TEXT("of each sale left after variable costs"), GPStyle::Muted,
		Cm >= 0.5 ? GPStyle::Good : (Cm >= 0.3 ? FLinearColor::White : GPStyle::Warn)));
	Tiles.Add(Tile(TEXT("Break-even sales, 30 days"), Cm > 0 ? M(gp::toCents(Fixed30 / Cm)) : FString(TEXT("-")), TEXT("to cover every other cost")));
	Add(Box, TileRow(Tiles), 14.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Staff: performance and development
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildStaffManagePanel(const gp::Business& B)
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	TSharedRef<SVerticalBox> Box = Column();

	// Header row
	TSharedRef<SHorizontalBox> Head = HBox();
	Fixed(Head, 170.f, Caption(TEXT("Person")));
	Fixed(Head, 100.f, Caption(TEXT("Performance")));
	Fixed(Head, 100.f, Caption(TEXT("Satisfaction")));
	Fixed(Head, 150.f, Caption(TEXT("Might leave")));
	Fixed(Head, 110.f, Caption(TEXT("Value, 30 days")));
	Fixed(Head, 120.f, Caption(TEXT("Certificates")));
	Head->AddSlot().FillWidth(1.f)[Caption(TEXT("Review"))];
	Add(Box, Head, 0.f);
	const bool bHr = W->hasSupport(B, "hr");
	for (const gp::Id Pid : B.staff)
	{
		const gp::Employee& E = W->people[static_cast<size_t>(Pid)];
		const gp::StaffStats St = W->staffStats(E);
		TSharedRef<SHorizontalBox> Row = HBox();
		TSharedRef<SVerticalBox> Who = Column();
		Add(Who, Text(S(E.name), 11, true, FLinearColor::White), 0.f);
		FString Sub = S(D.roles[static_cast<size_t>(E.role)].name);
		if (E.temp)
		{
			Sub += FString::Printf(TEXT(", %s until %s"), E.seasonal ? TEXT("seasonal") : TEXT("temp"), *S(gp::isoDay(E.tempUntil)));
		}
		if (E.trainingUntil >= W->today())
		{
			Sub += TEXT(", at training");
		}
		Add(Who, Text(Sub, 10, false, E.trainingUntil >= W->today() ? MWarn : MDim), 0.f);
		Fixed(Row, 170.f, Who);
		Fixed(Row, 100.f, Bar(St.performance, LevelColor(St.performance, 0.6, 0.42)));
		Fixed(Row, 100.f, Bar(St.satisfaction, LevelColor(St.satisfaction, 0.6, 0.4)));
		TSharedRef<SVerticalBox> Risk = Column();
		Add(Risk, Text(E.temp ? FString(TEXT("-")) : FString::Printf(TEXT("%.0f%% in 90 days"), St.leaveRisk * 100.0), 10, true,
			St.leaveRisk > 0.3 ? MBad : (St.leaveRisk > 0.12 ? MWarn : MText)), 0.f);
		Add(Risk, Text(S(St.leaveWhy), 10, false, MDim), 0.f);
		Fixed(Row, 150.f, Risk);
		const bool bNewHire = W->today() - E.hiredDay < 14 || B.state != gp::BizState::Open;
		Fixed(Row, 110.f, bNewHire ? Text(TEXT("too early"), 10, false, MDim) : Text(M(St.valueAdded), 11, true, St.valueAdded >= 0 ? MGood : MBad));
		FString Certs;
		for (const int32 C : E.certs)
		{
			Certs += (Certs.IsEmpty() ? TEXT("") : TEXT(", ")) + S(D.training[static_cast<size_t>(C)].name);
		}
		TSharedRef<SWidget> CertW = Text(E.certs.empty() ? FString(TEXT("none")) : FString::Printf(TEXT("%d"), static_cast<int32>(E.certs.size())), 10, false, E.certs.empty() ? MDim : MGood);
		Fixed(Row, 120.f, SNew(SBox).ToolTipText(FText::FromString(Certs.IsEmpty() ? FString(TEXT("No certificates yet")) : Certs))[CertW]);
		if (E.temp)
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[Btn(E.seasonal ? TEXT("Keep on") : FString::Printf(TEXT("Hire them (%s fee)"), *M(gp::toCents(D.economy.agencyBuyout))),
				[this, Pid]() { Run(Sim()->keepTemp(Pid)); }, GPStyle::EButton::Ghost)];
		}
		else
		{
			const bool bNeverReviewed = E.lastReview < 0;
			const FString Due = St.reviewDue ? FString::Printf(TEXT("due (%d days)"), St.daysSinceReview)
				: (bNeverReviewed ? FString::Printf(TEXT("first in %d days"), FMath::Max(1, 30 - St.daysSinceReview)) : FString::Printf(TEXT("%d days ago"), St.daysSinceReview));
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))[Text(Due, 10, false, St.reviewDue ? MWarn : MDim)];
			struct FOut { int32 Outcome; const TCHAR* Name; };
			const FOut Outs[] = {{gp::ReviewPraise, TEXT("Praise")}, {gp::ReviewRaise, TEXT("Raise 5%")}, {gp::ReviewBonus, TEXT("Bonus")}, {gp::ReviewWarning, TEXT("Warning")}};
			for (const FOut& O : Outs)
			{
				const int32 Outcome = O.Outcome;
				Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 4.f, 0.f))
				[
					Btn(O.Name, [this, Pid, Outcome]() { Run(Sim()->reviewEmployee(Pid, Outcome)); }, GPStyle::EButton::Ghost, St.daysSinceReview >= 30)
				];
			}
		}
		Add(Box, Row, 8.f);
	}
	if (B.staff.empty())
	{
		Add(Box, Text(TEXT("No staff yet."), 11, false, MDim), 6.f);
	}
	Add(Box, HintPara(bHr ? TEXT("Your HR coordinator runs reviews: no time from you. Reviews tell you more about each person; skipping them for months wears on morale.")
		: FString(TEXT("Each review takes ")) + TimeCost("review_employee") + TEXT(". Reviews tell you more about each person; skipping them for months wears on morale. "
		"Praise for weak work sets the bar low; a warning to a strong performer stings.")), 8.f);
	return Panel(Box, TEXT("Performance and reviews"));
}

TSharedRef<SWidget> SGrandPlanRoot::BuildStaffDevelopPanel(const gp::Business& B)
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	const gp::Id BizId = B.id;
	TSharedRef<SHorizontalBox> Cols = HBox();

	// Training
	TSharedRef<SVerticalBox> Train = Column();
	gp::Id Pick = static_cast<gp::Id>(FCString::Atoi(*Inputs.FindRef(TEXT("train_who"))));
	if (std::find(B.staff.begin(), B.staff.end(), Pick) == B.staff.end())
	{
		Pick = B.staff.empty() ? gp::kNoId : B.staff.front();
	}
	TSharedRef<SWrapBox> Who = SNew(SWrapBox).UseAllottedSize(true);
	for (const gp::Id Pid : B.staff)
	{
		const gp::Employee& E = W->people[static_cast<size_t>(Pid)];
		if (E.temp)
		{
			continue;
		}
		Who->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(S(E.name), [this, Pid]() { Inputs.Add(TEXT("train_who"), FString::FromInt(Pid)); bNeedsRebuild = true; },
			Pid == Pick ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)];
	}
	Add(Train, Who, 0.f);
	if (Pick != gp::kNoId && !W->people[static_cast<size_t>(Pick)].temp)
	{
		const gp::Employee& E = W->people[static_cast<size_t>(Pick)];
		for (const int C : W->coursesFor(E))
		{
			const gp::TrainingDef& Def = D.training[static_cast<size_t>(C)];
			TSharedRef<SHorizontalBox> Row = HBox();
			TSharedRef<SVerticalBox> Name = Column();
			Add(Name, Text(S(Def.name), 11, true, FLinearColor::White), 0.f);
			FString What;
			if (Def.effect == "sales") What = TEXT("draws more customers");
			else if (Def.effect == "spoilage") What = TEXT("less waste");
			else if (Def.effect == "insurance") What = TEXT("lower insurance");
			else if (Def.effect == "lead") What = TEXT("a better shift lead");
			else if (Def.effect == "speed") What = TEXT("faster service");
			else if (Def.effect == "finance") What = TEXT("better with the books");
			else What = TEXT("sharper craft");
			Add(Name, Text(FString::Printf(TEXT("%d day%s away, %s%s"), Def.days, Def.days == 1 ? TEXT("") : TEXT("s"), *What,
				Def.cert ? *FString::Printf(TEXT(", exam ~%.0f%% pass"), Def.passRate * 100.0) : TEXT("")), 10, false, MDim), 0.f);
			Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Name];
			const int32 Course = C;
			AddRow(Row, Btn(FString::Printf(TEXT("%s"), *M(gp::toCents(Def.cost))), [this, Pick, Course]() { Run(Sim()->startTraining(Pick, Course, bUseAssistant)); },
				GPStyle::EButton::Secondary, E.trainingUntil < W->today()), 0.f);
			Add(Train, Row, 6.f);
		}
	}
	Add(Train, HintPara(TEXT("Trained people do more and certificates impress customers and insurers. They also get noticed: their market value rises, and so does the chance a rival calls.")), 8.f);
	AddFill(Cols, Panel(Train, TEXT("Training and certificates")));

	// Temps and support jobs
	TSharedRef<SVerticalBox> Extra = Column();
	const int32 Core = D.roleIndex(D.types[static_cast<size_t>(B.type)].staffRole);
	Add(Extra, Caption(TEXT("Short-term help")), 0.f);
	{
		TSharedRef<SHorizontalBox> Ask = HBox();
		AddRow(Ask, Btn(TEXT("Ask the agency for profiles"), [this, BizId, Core]() { Run(Sim()->requestTemps(BizId, Core, false, bUseAssistant)); }, GPStyle::EButton::Secondary), 6.f);
		AddRow(Ask, Btn(TEXT("Ask the seasonal pool"), [this, BizId, Core]() { Run(Sim()->requestTemps(BizId, Core, true, bUseAssistant)); }, GPStyle::EButton::Secondary), 0.f);
		Add(Extra, Ask, 6.f);
		if (B.tempOffersDay == W->today())
		{
			for (const gp::Id Tp : B.tempOffers)
			{
				const gp::Employee& T = W->people[static_cast<size_t>(Tp)];
				TSharedRef<SVerticalBox> CardBox = Column();
				TSharedRef<SHorizontalBox> Top = HBox();
				AddRow(Top, SNew(SGrandPlanFace).Seed(static_cast<int32>(Tp)).Size(30.f).Mood(0.6f), 8.f);
				AddFill(Top, Text(S(T.name), 12, true, FLinearColor::White));
				AddRow(Top, Text(FString::Printf(TEXT("$%.2f/h"), T.terms.wage), 12, true, MText), 0.f);
				Add(CardBox, Top, 0.f);
				Add(CardBox, Text(FString::Printf(TEXT("Skill %.0f-%.0f, up to %d h a week, %s"), T.shownLo * 100.0, T.shownHi * 100.0, T.terms.maxHoursWeek,
					T.seasonal ? TEXT("seasonal: unscreened") : TEXT("agency: screened")), 10, false, MDim), 2.f);
				if (!T.notes.empty())
				{
					Add(CardBox, Text(S(T.notes.back()), 10, false, MText), 2.f);
				}
				TSharedRef<SHorizontalBox> Book = HBox();
				const int32 AgencyDays[] = {1, 7, 30};
				const int32 SeasonDays[] = {30, 60, 90};
				for (int32 Di = 0; Di < 3; ++Di)
				{
					const int32 Dd = T.seasonal ? SeasonDays[Di] : AgencyDays[Di];
					AddRow(Book, Btn(FString::Printf(TEXT("%d day%s"), Dd, Dd == 1 ? TEXT("") : TEXT("s")), [this, BizId, Tp, Dd]() { Run(Sim()->hireTempProfile(BizId, Tp, Dd)); },
						GPStyle::EButton::Chip), 4.f);
				}
				Add(CardBox, Book, 4.f);
				Add(Extra, Panel(CardBox), 4.f);
			}
		}
	}
	Add(Extra, Para(FString::Printf(TEXT("Agency temps cost about %.0f%% more an hour and are screened; seasonal hires cost %.0f%% more and are not. Profiles are good for today only."),
		D.economy.tempMarkup * 100.0, D.economy.seasonalMarkup * 100.0), MDim, 10), 2.f); // wraps: it ran past the panel
	Add(Extra, Caption(TEXT("Office jobs for a bigger team")), 16.f);
	const char* Support[] = {"bookkeeper", "hr", "manager"};
	const TCHAR* SupportDoes[] = {TEXT("files the weekly books, catches cash errors"), TEXT("runs reviews, keeps morale up, fends off poachers"),
		TEXT("runs the floor: faster crews, less waste")};
	for (int32 Si = 0; Si < 3; ++Si)
	{
		const int32 Role = D.roleIndex(Support[Si]);
		if (Role < 0)
		{
			continue;
		}
		const int32 Need = W->supportRoleMinStaff(Role);
		const bool bHave = W->hasSupport(B, Support[Si]);
		bool bPosted = false;
		for (const gp::JobPosting& P : W->postings)
		{
			bPosted = bPosted || (P.business == BizId && P.role == Role);
		}
		TSharedRef<SHorizontalBox> Row = HBox();
		TSharedRef<SVerticalBox> Name = Column();
		Add(Name, Text(S(D.roles[static_cast<size_t>(Role)].name), 11, true, FLinearColor::White), 0.f);
		Add(Name, Text(SupportDoes[Si], 10, false, MDim), 0.f);
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Name];
		if (bHave)
		{
			AddRow(Row, Pill(TEXT("On staff"), GPStyle::Good), 0.f);
		}
		else if (static_cast<int32>(B.staff.size()) < Need)
		{
			AddRow(Row, Text(FString::Printf(TEXT("from %d staff"), Need), 10, false, MDim), 0.f);
		}
		else
		{
			AddRow(Row, Btn(bPosted ? FString(TEXT("Posted")) : FString(TEXT("Post the job")), [this, BizId, Role]() { Run(Sim()->postJob(BizId, Role, bUseAssistant)); },
				GPStyle::EButton::Secondary, !bPosted), 0.f);
		}
		Add(Extra, Row, 8.f);
	}
	AddFill(Cols, Panel(Extra, TEXT("Temps and office jobs")), 0.f);
	return Cols;
}

// ---------------------------------------------------------------------------------------
// Marketing: who buys
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildDemographicsPanel(const gp::Business& B)
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	const std::vector<gp::SegmentInsight> Rows = W->demographics(B);
	TSharedRef<SVerticalBox> Box = Column();
	TSharedRef<SHorizontalBox> Head = HBox();
	Fixed(Head, 170.f, Caption(TEXT("Segment")));
	Fixed(Head, 160.f, Caption(TEXT("Your customers / city")));
	Fixed(Head, 70.f, Caption(TEXT("Index")));
	Fixed(Head, 80.f, Caption(TEXT("Nearby")));
	Fixed(Head, 100.f, Caption(TEXT("Know you")));
	Fixed(Head, 100.f, Caption(TEXT("Reputation")));
	Fixed(Head, 90.f, Caption(TEXT("Ad reach")));
	Head->AddSlot().FillWidth(1.f)[Caption(TEXT("Spend, city"))];
	Add(Box, Head, 0.f);
	int32 Best = -1;
	double BestGap = 0;
	for (const gp::SegmentInsight& X : Rows)
	{
		// Room to grow: people who spend on this, know you little, and like you when they come.
		const double Gap = gp::toDollars(X.spendPerYear) * (1.0 - X.awareness) * X.reputation;
		if (Gap > BestGap)
		{
			BestGap = Gap;
			Best = X.segment;
		}
		TSharedRef<SHorizontalBox> Row = HBox();
		Fixed(Row, 170.f, Text(S(D.segments[static_cast<size_t>(X.segment)].name), 11, true, FLinearColor::White));
		TSharedRef<SVerticalBox> Pair = Column();
		Add(Pair, Bar(X.customerShare, GPStyle::Accent, 140.f), 0.f);
		Add(Pair, Bar(X.cityShare, GPStyle::Faint, 140.f), 3.f);
		Fixed(Row, 160.f, SNew(SBox).ToolTipText(FText::FromString(FString::Printf(TEXT("%.0f%% of your customers, %.0f%% of the city"), X.customerShare * 100.0, X.cityShare * 100.0)))[Pair]);
		Fixed(Row, 70.f, Text(FString::Printf(TEXT("%.0f"), X.index * 100.0), 11, true, X.index >= 1.2 ? MGood : (X.index <= 0.7 ? MWarn : MText)));
		Fixed(Row, 80.f, Text(Pct(X.nearShare), 10, false, MDim));
		Fixed(Row, 100.f, Bar(X.awareness, LevelColor(X.awareness, 0.5, 0.25)));
		Fixed(Row, 100.f, Bar(X.reputation, LevelColor(X.reputation, 0.6, 0.45)));
		Fixed(Row, 90.f, Text(X.adReach > 0 ? FString::Printf(TEXT("+%.1f%%"), X.adReach * 100.0) : FString(TEXT("-")), 10, false, X.adReach > 0 ? MGood : MDim));
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Text(MS(X.spendPerYear) + TEXT("/yr"), 10, false, MDim)];
		Add(Box, Row, 8.f);
	}
	if (Best >= 0)
	{
		Add(Box, Text(FString::Printf(TEXT("Most room to grow: %s. They spend on this, like you when they come, and many have not heard of you."),
			*S(D.segments[static_cast<size_t>(Best)].name)), 11, false, MGood), 10.f);
	}
	Add(Box, HintPara(TEXT("Index 100 means a group buys from you as much as its share of the city; above 100 they over-index. Ad reach is awareness gained per $100 from campaigns running now. "
		"Customer mix builds up over a few weeks of trading.")), 6.f);
	return Panel(Box, TEXT("Who buys from you"));
}

// ---------------------------------------------------------------------------------------
// Growth
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildGrowth()
{
	gp::World* W = Sim();
	gp::Business* B = Selected();
	if (!B)
	{
		return BuildNoBusiness();
	}
	const gp::GameData& D = W->data;
	const gp::Id BizId = B->id;
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, BuildBusinessPicker());
	Add(Box, Heading(TEXT("Growth and tools"), S(B->name)), 4.f);

	const gp::Money Cap = W->stockCapacity(*B);
	const gp::Money Held = W->stockValue(*B);
	bool bHasStock = false;
	for (const gp::ProductDef& Pd : D.types[static_cast<size_t>(B->type)].products)
	{
		bHasStock = bHasStock || Pd.stocked;
	}
	TArray<TSharedRef<SWidget>> Tiles;
	if (bHasStock) Tiles.Add(Tile(TEXT("Stock room used"), FString::Printf(TEXT("%.0f%%"), Cap > 0 ? static_cast<double>(Held) / static_cast<double>(Cap) * 100.0 : 0.0),
		FString::Printf(TEXT("%s of %s at cost"), *MS(Held), *MS(Cap)), Held > Cap * 9 / 10 ? GPStyle::Warn : GPStyle::Muted));
	gp::Money Monthly = 0;
	for (const gp::UpgradeState& U : B->upgrades)
	{
		Monthly += W->upgradeMonthly(*B, D.upgrades[static_cast<size_t>(U.def)]);
	}
	Tiles.Add(Tile(TEXT("Tools and extras, monthly"), M(Monthly), FString::Printf(TEXT("%d in use"), static_cast<int32>(B->upgrades.size()))));
	Add(Box, TileRow(Tiles), 4.f);

	struct FKind { const char* Kind; const TCHAR* Title; };
	const FKind Kinds[] = {{"line", TEXT("Product lines")}, {"expansion", TEXT("More room and stations")}, {"software", TEXT("Software")}, {"storage", TEXT("Storage")}};
	for (const FKind& K : Kinds)
	{
		const std::vector<int> Options = W->upgradesFor(B->type, K.Kind);
		if (Options.empty())
		{
			continue;
		}
		TSharedRef<SVerticalBox> List = Column();
		for (const int Opt : Options)
		{
			const gp::UpgradeDef& U = D.upgrades[static_cast<size_t>(Opt)];
			const bool bHave = W->hasUpgrade(*B, Opt);
			bool bReady = false;
			for (const gp::UpgradeState& St : B->upgrades)
			{
				bReady = bReady || (St.def == Opt && St.readyDay <= W->today());
			}
			TSharedRef<SHorizontalBox> Row = HBox();
			AddRow(Row, Icon(KindIcon(U.kind), 26.f, bHave ? GPStyle::Good : GPStyle::Faint), 12.f);
			TSharedRef<SVerticalBox> Name = Column();
			Add(Name, Text(S(U.name), 12, true, FLinearColor::White), 0.f);
			Add(Name, Text(S(U.blurb), 10, false, MDim), 2.f);
			Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Name];
			const gp::Money Mo = W->upgradeMonthly(*B, U);
			FString Price;
			if (U.setup > 0)
			{
				Price = MS(gp::toCents(U.setup));
			}
			if (Mo > 0)
			{
				Price += (Price.IsEmpty() ? TEXT("") : TEXT(" + ")) + MS(Mo) + TEXT("/mo");
			}
			if (U.effect == "capacity" && U.value2 > 0)
			{
				Price += TEXT(" + rent");
			}
			Fixed(Row, 150.f, Text(Price.IsEmpty() ? FString(TEXT("free")) : Price, 11, false, MText));
			if (bHave)
			{
				AddRow(Row, Pill(bReady ? TEXT("In use") : TEXT("Being set up"), bReady ? GPStyle::Good : GPStyle::Warn), 8.f);
				AddRow(Row, Btn(TEXT("Stop"), [this, BizId, Opt]() { Run(Sim()->removeUpgrade(BizId, Opt)); }, GPStyle::EButton::Ghost), 0.f);
			}
			else
			{
				const bool bBigEnough = static_cast<int32>(B->staff.size()) >= U.minStaff;
				AddRow(Row, Btn(bBigEnough ? FString(TEXT("Add ")) + TimeCost("add_upgrade", bUseAssistant) : FString::Printf(TEXT("from %d staff"), U.minStaff),
					[this, BizId, Opt]() { Run(Sim()->addUpgrade(BizId, Opt, bUseAssistant)); }, GPStyle::EButton::Secondary, bBigEnough), 0.f);
			}
			Add(List, Row, 8.f);
		}
		Add(Box, Panel(List, K.Title), 10.f);
	}
	Add(Box, HintPara(TEXT("New lines and more room bring more customers only if people want them here and the team can serve them. Nothing is guaranteed: watch the numbers for a month.")), 6.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Deals
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildDeals()
{
	gp::World* W = Sim();
	gp::Business* B = Selected();
	if (!B)
	{
		return BuildNoBusiness();
	}
	const gp::GameData& D = W->data;
	const gp::Id BizId = B->id;
	TSharedRef<SVerticalBox> Box = Column();
	Add(Box, BuildBusinessPicker());
	Add(Box, Heading(TEXT("Deals"), S(B->name)), 4.f);

	// Valuation
	const gp::Valuation V = W->valuation(*B);
	TArray<TSharedRef<SWidget>> Tiles;
	Tiles.Add(Tile(TEXT("Worth, roughly"), MS(V.low) + TEXT(" - ") + MS(V.high), S(V.basis)));
	Tiles.Add(Tile(TEXT("Yearly earnings"), MS(V.earnings), TEXT("before depreciation and interest"), GPStyle::Muted, V.earnings >= 0 ? FLinearColor::White : GPStyle::Bad));
	Tiles.Add(Tile(TEXT("Yearly sales"), MS(V.revenue), FString()));
	Tiles.Add(Tile(TEXT("Debt"), MS(V.debt), TEXT("this business's loans, wages and taxes; your personal line is not counted")));
	Add(Box, TileRow(Tiles), 4.f);
	{
		// How the number is built, line by line, and how keen buyers would really be.
		TSharedRef<SVerticalBox> Bd = Column();
		for (const gp::Valuation::Line& L : V.lines)
		{
			TSharedRef<SHorizontalBox> Row = HBox();
			Fixed(Row, 240.f, Text(S(L.label), 11, false, MText));
			Fixed(Row, 120.f, Text(MS(L.amount), 11, true, L.amount < 0 ? GPStyle::Bad : FLinearColor::White));
			AddFill(Row, Text(S(L.note), 10, false, GPStyle::Muted));
			Add(Bd, Row, 2.f);
		}
		TSharedRef<SHorizontalBox> Tot = HBox();
		Fixed(Tot, 240.f, Text(TEXT("Middle estimate"), 11, true, MText));
		Fixed(Tot, 120.f, Text(MS(V.mid), 12, true, FLinearColor::White));
		Add(Bd, Tot, 6.f);
		Add(Bd, Text(S(V.appetite), 11, false, V.buyerOdds >= 0.35 ? MGood : GPStyle::Muted), 8.f);
		Add(Box, Panel(Bd, TEXT("How the price is built")), 6.f);
	}

	if (B->state != gp::BizState::Open)
	{
		// Nobody invests in, buys or franchises a place that has not traded yet.
		Add(Box, Panel(Para(TEXT("Investors, buyers and franchisees want to see a business trading. These deals open up once it is open; for now the price is mostly what it owns."), GPStyle::Muted, 11),
			TEXT("Not trading yet")), 10.f);
		return Box;
	}

	TSharedRef<SHorizontalBox> Cols = HBox();
	// Investors
	TSharedRef<SVerticalBox> Inv = Column();
	if (B->investorShare > 0)
	{
		Add(Inv, Text(FString::Printf(TEXT("Investors own %.0f%%. They put in %s and have had %s in dividends."), B->investorShare * 100.0, *M(B->investorPaidIn), *M(B->dividendsPaid)),
			11, false, MText), 0.f);
	}
	TSharedRef<SWrapBox> Stakes = SNew(SWrapBox).UseAllottedSize(true);
	const double Shares[] = {0.1, 0.2, 0.3, 0.4};
	for (const double Sh : Shares)
	{
		if (B->investorShare + Sh > 0.49 + 1e-9)
		{
			continue;
		}
		const gp::Money Offer = W->stakeOffer(*B, Sh);
		Stakes->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(FString::Printf(TEXT("Sell %.0f%% for ~%s"), Sh * 100.0, *MS(Offer)),
			[this, BizId, Sh]() { Run(Sim()->sellStake(BizId, Sh)); }, GPStyle::EButton::Secondary, Offer > 0)];
	}
	Add(Inv, Stakes, 8.f);
	if (B->investorShare > 0)
	{
		Add(Inv, Btn(TEXT("Buy the investors out"), [this, BizId]() { Run(Sim()->buyBackStake(BizId)); }, GPStyle::EButton::Ghost), 4.f);
	}
	Add(Inv, HintPara(FString(TEXT("Investors pay cash into the business now and take half of each quarter's profit, in proportion. Pitching takes ")) + TimeCost("pitch_investors") +
		TEXT(" and they may pass.")), 8.f);
	AddFill(Cols, Panel(Inv, TEXT("Outside investors")));

	// Selling
	TSharedRef<SVerticalBox> Sell = Column();
	if (B->askingPrice > 0)
	{
		Add(Sell, Text(FString::Printf(TEXT("Listed at %s since %s."), *M(B->askingPrice), *S(gp::isoDay(B->listedDay))), 11, false, MText), 0.f);
		if (B->saleOffer > 0 && W->today() <= B->saleOfferUntil)
		{
			Add(Sell, Text(FString::Printf(TEXT("Offer: %s from %s, until %s"), *M(B->saleOffer), *S(B->saleBuyer), *S(gp::isoDay(B->saleOfferUntil))), 13, true, MGood), 8.f);
			Add(Sell, PrimaryButton(TEXT("Accept and sell"), [this, BizId]() { Run(Sim()->acceptSaleOffer(BizId)); }), 6.f);
		}
		else
		{
			Add(Sell, Text(TEXT("No offer yet."), 10, false, MDim), 6.f);
		}
		Add(Sell, Btn(TEXT("Take it off the market"), [this, BizId]() { Run(Sim()->unlistBusiness(BizId)); }, GPStyle::EButton::Ghost), 8.f);
	}
	else
	{
		TSharedRef<SHorizontalBox> Ask = HBox();
		AddRow(Ask, Text(TEXT("Asking $"), 11, false, MDim), 4.f);
		AddRow(Ask, Input(TEXT("deal_ask"), FString::Printf(TEXT("%.0f"), gp::toDollars(V.high)), 110.f), 8.f);
		AddRow(Ask, Btn(FString(TEXT("List for sale ")) + TimeCost("list_business"), [this, BizId]() { Run(Sim()->listBusiness(BizId, gp::toCents(InputNumber(TEXT("deal_ask"))))); }), 0.f);
		Add(Sell, Ask, 0.f);
	}
	Add(Sell, HintPara(TEXT("Buyers take the staff, lease and debts. A price near the low end sells faster; above the high end, few will call.")), 8.f);
	AddFill(Cols, Panel(Sell, TEXT("Sell the business")), 0.f);
	Add(Box, Cols, 10.f);

	// Franchising and merging
	TSharedRef<SHorizontalBox> Cols2 = HBox();
	TSharedRef<SVerticalBox> Fr = Column();
	const std::vector<gp::Id> Units = W->franchisees(BizId);
	if (B->franchising || !Units.empty())
	{
		Add(Fr, Text(FString::Printf(TEXT("%d franchise%s, %s in fees and royalties so far."), static_cast<int32>(Units.size()), Units.size() == 1 ? TEXT("") : TEXT("s"),
			*M(B->royaltiesTotal)), 11, false, MText), 0.f);
		for (const gp::Id U : Units)
		{
			const gp::Business& Ub = W->businesses[static_cast<size_t>(U)];
			double Rep = 0;
			for (size_t Si = 0; Si < D.segments.size(); ++Si)
			{
				Rep += Ub.reputation[Si] / static_cast<double>(D.segments.size());
			}
			TSharedRef<SHorizontalBox> Row = HBox();
			Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Text(S(Ub.name), 11)];
			Fixed(Row, 110.f, Bar(Rep, LevelColor(Rep, 0.6, 0.45)));
			Add(Fr, Row, 6.f);
		}
		if (B->franchising)
		{
			Add(Fr, Btn(TEXT("Stop selling new franchises"), [this, BizId]() { Run(Sim()->stopFranchising(BizId)); }, GPStyle::EButton::Ghost), 8.f);
		}
	}
	if (!B->franchising)
	{
		TSharedRef<SWrapBox> Roy = SNew(SWrapBox).UseAllottedSize(true);
		const double Rates[] = {0.04, 0.06, 0.08};
		for (const double R : Rates)
		{
			Roy->AddSlot().Padding(FMargin(0.f, 0.f, 6.f, 6.f))[Btn(FString::Printf(TEXT("Franchise at %.0f%% royalty"), R * 100.0),
				[this, BizId, R]() { Run(Sim()->startFranchising(BizId, R)); })];
		}
		Add(Fr, Roy, 6.f);
		Add(Fr, Text(FString::Printf(TEXT("Setup %s; each franchisee pays %s up front."), *M(gp::toCents(D.economy.franchiseSetup)), *M(gp::toCents(D.economy.franchiseFee))),
			10, false, MDim), 2.f);
	}
	Add(Fr, HintPara(TEXT("Franchisees run their own units under your name. You do not choose them; a bad one drags the brand down. Lower royalties attract more of them.")), 8.f);
	AddFill(Cols2, Panel(Fr, TEXT("Franchising")));

	TSharedRef<SVerticalBox> Mg = Column();
	int32 Siblings = 0;
	for (const gp::Id Other : W->playerBusinesses())
	{
		const gp::Business& Ob = W->businesses[static_cast<size_t>(Other)];
		if (Other == BizId || Ob.type != B->type)
		{
			continue;
		}
		++Siblings;
		TSharedRef<SHorizontalBox> Row = HBox();
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Text(S(Ob.name), 11)];
		AddRow(Row, Btn(FString(TEXT("Fold it into this one ")) + TimeCost("merge_businesses"), [this, Other, BizId]() { Run(Sim()->mergeBusinesses(Other, BizId)); }), 0.f);
		Add(Mg, Row, 6.f);
	}
	if (Siblings == 0)
	{
		Add(Mg, Text(TEXT("You own no other business of this kind."), 11, false, MDim), 0.f);
	}
	Add(Mg, HintPara(TEXT("Merging moves staff, stock, vehicles, cash and loans into this business and closes the other premises. Most of its customers follow.")), 8.f);
	AddFill(Cols2, Panel(Mg, TEXT("Merge")), 0.f);
	Add(Box, Cols2, 10.f);

	Add(Box, BuildContractsPanel(*B), 10.f);

	// Buying rivals
	TSharedRef<SVerticalBox> Buy = Column();
	std::vector<std::pair<double, gp::Id>> Rivals;
	for (const gp::Business& Ob : W->businesses)
	{
		if (Ob.playerOwned || Ob.state != gp::BizState::Open || Ob.type != B->type || Ob.franchiseOf != gp::kNoId)
		{
			continue;
		}
		Rivals.push_back({-W->distanceKm(Ob.district, B->district), Ob.id});
	}
	std::sort(Rivals.begin(), Rivals.end(), [](const std::pair<double, gp::Id>& A, const std::pair<double, gp::Id>& C) { return A.first > C.first; });
	int32 Shown = 0;
	for (const auto& Pr : Rivals)
	{
		if (Shown++ >= 8)
		{
			break;
		}
		const gp::Business& Ob = W->businesses[static_cast<size_t>(Pr.second)];
		const gp::Valuation Ov = W->valuation(Ob);
		const gp::Id Target = Ob.id;
		const FString Key = FString::Printf(TEXT("offer_biz_%d"), Target);
		TSharedRef<SHorizontalBox> Row = HBox();
		TSharedRef<SVerticalBox> Name = Column();
		Add(Name, Text(S(Ob.name), 11, true, FLinearColor::White), 0.f);
		Add(Name, Text(FString::Printf(TEXT("%s, %.1f km away%s"), *S(D.districts[static_cast<size_t>(Ob.district)].name), -Pr.first,
			Ob.askingPrice > 0 ? *FString::Printf(TEXT(", listed at %s"), *MS(Ob.askingPrice)) : TEXT("")), 10, false, MDim), 0.f);
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Name];
		Fixed(Row, 150.f, Text(TEXT("est. ") + MS(Ov.low) + TEXT(" - ") + MS(Ov.high), 10, false, MDim));
		AddRow(Row, Text(TEXT("$"), 10, false, MDim), 2.f);
		AddRow(Row, Input(Key, FString::Printf(TEXT("%.0f"), gp::toDollars(Ov.mid)), 100.f), 6.f);
		AddRow(Row, Btn(TEXT("Make an offer"), [this, Target, Key]() { Run(Sim()->offerForBusiness(Target, gp::toCents(InputNumber(Key)))); }, GPStyle::EButton::Secondary,
			Ob.offerRefusedUntil <= W->today()), 0.f);
		Add(Buy, Row, 8.f);
	}
	if (Rivals.empty())
	{
		Add(Buy, Text(TEXT("No rivals of this kind in the city."), 11, false, MDim), 0.f);
	}
	Add(Buy, HintPara(FString(TEXT("Every owner has a price in mind that you never see. Too low and they stop talking for a month. Paid from your personal cash; each offer takes ")) +
		TimeCost("make_offer") + TEXT(".")), 8.f);
	Add(Box, Panel(Buy, TEXT("Buy a rival")), 10.f);
	return Box;
}

// ---------------------------------------------------------------------------------------
// Niche (Business overview) and trade contracts (Deals)
// ---------------------------------------------------------------------------------------

TSharedRef<SWidget> SGrandPlanRoot::BuildNichePanel(const gp::Business& B)
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	const gp::Id BizId = B.id;
	TSharedRef<SVerticalBox> Box = Column();
	const std::vector<int> Options = W->nichesFor(B.type);
	TSharedRef<SHorizontalBox> Cards = HBox();
	auto Option = [&](int32 NicheIdx)
	{
		const bool bOn = B.niche == NicheIdx;
		TSharedRef<SVerticalBox> C = Column();
		if (NicheIdx < 0)
		{
			Add(C, Text(TEXT("Everyone"), 12, true, FLinearColor::White), 0.f);
			Add(C, Text(TEXT("A broad offer for the whole neighbourhood"), 10, false, MDim), 2.f);
		}
		else
		{
			const gp::NicheDef& N = D.niches[static_cast<size_t>(NicheIdx)];
			Add(C, Text(S(N.name), 12, true, FLinearColor::White), 0.f);
			Add(C, Text(S(N.blurb), 10, false, MDim), 2.f);
			FString Who;
			for (const auto& P : N.segments)
			{
				const int32 Si = D.segmentIndex(P.first);
				if (Si >= 0 && P.second > 1.0)
				{
					Who += (Who.IsEmpty() ? TEXT("") : TEXT(", ")) + S(D.segments[static_cast<size_t>(Si)].name);
				}
			}
			Add(C, Text(TEXT("For: ") + Who, 10, false, MGood), 4.f);
			Add(C, Text(FString::Printf(TEXT("Spend per visit %+.0f%%%s"), (N.ticket - 1.0) * 100.0, N.minTier > 1 ? *FString::Printf(TEXT(", needs tier %d kit"), N.minTier) : TEXT("")),
				10, false, B.kitTier < N.minTier ? MWarn : MDim), 2.f);
		}
		Add(C, Btn(bOn ? FString(TEXT("Current")) : FString(TEXT("Reposition ")) + TimeCost("set_niche"), [this, BizId, NicheIdx]() { Run(Sim()->setNiche(BizId, NicheIdx)); },
			bOn ? GPStyle::EButton::ChipActive : GPStyle::EButton::Secondary, !bOn), 8.f);
		Cards->AddSlot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 10.f, 0.f))[Card(C)];
	};
	Option(-1);
	for (const int N : Options)
	{
		Option(N);
	}
	Add(Box, Cards, 0.f);
	Add(Box, HintPara(TEXT("A niche draws its crowd harder and pushes others away. Repositioning costs new signs and menus, and some regulars need time to notice.")), 8.f);
	return Panel(Box, TEXT("Who is this business for"));
}

TSharedRef<SWidget> SGrandPlanRoot::BuildContractsPanel(const gp::Business& B)
{
	gp::World* W = Sim();
	const gp::GameData& D = W->data;
	const gp::Id BizId = B.id;
	TSharedRef<SVerticalBox> Box = Column();
	int32 Rows = 0;
	for (const gp::TradeContract& C : W->contracts)
	{
		const bool bMine = C.supplier == BizId || C.buyer == BizId;
		if (!bMine || C.state == 2 || (C.state == 0 && W->today() > C.offerUntil))
		{
			continue;
		}
		++Rows;
		const gp::LinkDef& L = D.links[static_cast<size_t>(C.link)];
		const bool bSupplier = C.supplier == BizId;
		const gp::Business& Other = W->businesses[static_cast<size_t>(bSupplier ? C.buyer : C.supplier)];
		const gp::Id Cid = C.id;
		TSharedRef<SHorizontalBox> Row = HBox();
		AddRow(Row, Icon(C.internal ? TEXT("ui_factory") : TEXT("ui_list"), 24.f, C.state == 0 ? GPStyle::Warn : GPStyle::Good), 10.f);
		TSharedRef<SVerticalBox> Name = Column();
		Add(Name, Text(FString::Printf(TEXT("%s %s %s"), *S(L.what), bSupplier ? TEXT("for") : TEXT("from"), *S(Other.name)), 11, true, FLinearColor::White), 0.f);
		Add(Name, Text(C.state == 0 ? FString::Printf(TEXT("Offer, open until %s; runs until %s"), *S(gp::isoDay(C.offerUntil)), *S(gp::isoDay(C.end)))
			: (C.internal ? FString(TEXT("In-house supply")) : FString::Printf(TEXT("Until %s"), *S(gp::isoDay(C.end)))), 10, false, MDim), 0.f);
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Name];
		Fixed(Row, 120.f, Text(M(C.monthly) + TEXT("/mo"), 11, true, bSupplier ? MGood : MText));
		if (C.state == 0)
		{
			AddRow(Row, Btn(TEXT("Accept"), [this, Cid]() { Run(Sim()->acceptContract(Cid)); }, GPStyle::EButton::Primary), 6.f);
			AddRow(Row, Btn(TEXT("Decline"), [this, Cid]() { Run(Sim()->declineContract(Cid)); }, GPStyle::EButton::Ghost), 0.f);
		}
		else
		{
			AddRow(Row, Btn(TEXT("End"), [this, Cid]() { Run(Sim()->endContract(Cid)); }, GPStyle::EButton::Ghost), 0.f);
		}
		Add(Box, Row, 8.f);
	}
	// In-house supply between the player's own businesses.
	for (const gp::Id Other : W->playerBusinesses())
	{
		if (Other == BizId)
		{
			continue;
		}
		const gp::Business& Ob = W->businesses[static_cast<size_t>(Other)];
		for (const int Li : W->linksFrom(B.type))
		{
			const gp::LinkDef& L = D.links[static_cast<size_t>(Li)];
			if (L.buyer != Ob.type || L.saving <= 0)
			{
				continue;
			}
			bool bActive = false;
			for (const gp::TradeContract& C : W->contracts)
			{
				bActive = bActive || (C.state == 1 && C.internal && C.supplier == BizId && C.buyer == Other);
			}
			if (bActive)
			{
				continue;
			}
			++Rows;
			const int32 LinkIdx = Li;
			TSharedRef<SHorizontalBox> Row = HBox();
			AddRow(Row, Icon(TEXT("ui_factory"), 24.f, GPStyle::Faint), 10.f);
			Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Text(FString::Printf(TEXT("Supply %s to your %s"), *S(L.what).ToLower(), *S(Ob.name)), 11)];
			AddRow(Row, Btn(FString(TEXT("Set up ")) + TimeCost("sign_contract"), [this, BizId, Other, LinkIdx]() { Run(Sim()->supplyInHouse(BizId, Other, LinkIdx)); }), 0.f);
			Add(Box, Row, 8.f);
		}
	}
	if (Rows == 0)
	{
		FString Buyers;
		for (const int Li : W->linksFrom(B.type))
		{
			Buyers += (Buyers.IsEmpty() ? TEXT("") : TEXT(", ")) + S(D.types[static_cast<size_t>(D.links[static_cast<size_t>(Li)].buyer)].name).ToLower();
		}
		Add(Box, Text(Buyers.IsEmpty() ? FString(TEXT("This kind of business sells to the public, not to other businesses."))
			: TEXT("No contracts yet. Buyers to expect: ") + Buyers + TEXT("."), 11, false, MDim), 0.f);
	}
	Add(Box, HintPara(TEXT("Other businesses offer monthly contracts when your reputation is good. Supplying your own businesses keeps the margin in your group.")), 8.f);
	return Panel(Box, TEXT("Trade contracts"));
}
