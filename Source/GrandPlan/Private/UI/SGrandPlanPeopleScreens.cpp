// People screens: the person file popup (interview, checks, offer negotiation, contract),
// the job-terms editor, and the owner's shift planner.
#include "UI/SGrandPlanRoot.h"

#include "GrandPlanSimSubsystem.h"
#include "UI/GrandPlanStyle.h"
#include "UI/GrandPlanWidgets.h"
#include "UI/SGrandPlanCharts.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"

using namespace GPUI;

namespace GPPeople
{
	FString TopicTitle(const FString& Topic)
	{
		if (Topic == TEXT("skill")) return TEXT("Skill and craft");
		if (Topic == TEXT("reliability")) return TEXT("Reliability");
		if (Topic == TEXT("friendliness")) return TEXT("With customers");
		if (Topic == TEXT("teamwork")) return TEXT("Teamwork");
		if (Topic == TEXT("flexibility")) return TEXT("Flexibility");
		if (Topic == TEXT("honesty")) return TEXT("Honesty");
		if (Topic == TEXT("ambition")) return TEXT("Ambition");
		if (Topic == TEXT("wage")) return TEXT("Pay");
		if (Topic == TEXT("wants")) return TEXT("What they want");
		return Topic;
	}

	FString AmbitionText(int32 Ambition)
	{
		switch (Ambition)
		{
		case 0: return TEXT("Content in the job");
		case 1: return TEXT("Wants to lead a team");
		case 2: return TEXT("Wants to manage");
		default: return TEXT("Dreams of their own business");
		}
	}

	TSharedRef<SWidget> TraitRow(const FString& Name, double Lo, double Hi, const FLinearColor& Color)
	{
		const bool bUnknown = Hi - Lo > 0.95;
		TSharedRef<SHorizontalBox> Row = HBox();
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(110.f)[TextLabel(Name, 10, false, GPStyle::Muted)]];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
		[
			SNew(SGrandPlanRangeBar).Lo(static_cast<float>(Lo)).Hi(static_cast<float>(Hi)).Width(150.f).Color(Color)
		];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			TextLabel(bUnknown ? FString(TEXT("unknown")) : FString::Printf(TEXT("%.0f-%.0f"), Lo * 100.0, Hi * 100.0), 10, !bUnknown,
				bUnknown ? GPStyle::Faint : GPStyle::Text)
		];
		return Row;
	}
}

using namespace GPPeople;

gp::JobTerms SGrandPlanRoot::ReadTerms(const FString& Prefix, const gp::JobTerms& Defaults) const
{
	auto Num_ = [this, &Prefix](const TCHAR* Field, double Fallback)
	{
		const FString* V = Inputs.Find(Prefix + Field);
		return V ? FCString::Atod(**V) : Fallback;
	};
	auto Flag = [this, &Prefix](const TCHAR* Field, bool Fallback)
	{
		const FString* V = Inputs.Find(Prefix + Field);
		return V ? *V == TEXT("1") : Fallback;
	};
	gp::JobTerms T;
	T.wage = Num_(TEXT("wage"), Defaults.wage);
	T.retirementMatch = Num_(TEXT("retire"), Defaults.retirementMatch * 100.0) / 100.0;
	T.healthInsurance = Flag(TEXT("insurance"), Defaults.healthInsurance);
	T.bonusPct = Num_(TEXT("bonus"), Defaults.bonusPct * 100.0) / 100.0;
	T.profitShare = Num_(TEXT("profit"), Defaults.profitShare * 100.0) / 100.0;
	T.overtimeMult = Num_(TEXT("overtime"), Defaults.overtimeMult);
	T.paidDaysOff = static_cast<int>(Num_(TEXT("daysoff"), Defaults.paidDaysOff));
	T.maxHoursWeek = static_cast<int>(Num_(TEXT("maxhours"), Defaults.maxHoursWeek));
	T.fixedSchedule = Flag(TEXT("fixed"), Defaults.fixedSchedule);
	T.weekendsOff = Flag(TEXT("weekends"), Defaults.weekendsOff);
	return T;
}

TSharedRef<SWidget> SGrandPlanRoot::BuildTermsEditor(const FString& Prefix, const gp::JobTerms& Defaults)
{
	gp::World* W = Sim();
	const gp::JobTerms Now = ReadTerms(Prefix, Defaults);
	TSharedRef<SVerticalBox> Box = Column();
	auto Field = [this, &Box, &Prefix](const FString& Label, const TCHAR* Key, const FString& Value, const FString& Unit)
	{
		TSharedRef<SHorizontalBox> Row = HBox();
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(150.f)[TextLabel(Label, 10, false, GPStyle::Muted)]];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))[Input(Prefix + Key, Value, 64.f)];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[TextLabel(Unit, 10, false, GPStyle::Faint)];
		Add(Box, Row, 4.f);
	};
	auto Toggle = [this, &Box, &Prefix](const FString& Label, const TCHAR* Key, bool bOn)
	{
		const FString K = Prefix + Key;
		TSharedRef<SHorizontalBox> Row = HBox();
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(150.f)[TextLabel(Label, 10, false, GPStyle::Muted)]];
		Row->AddSlot().AutoWidth()[Btn(bOn ? TEXT("Yes") : TEXT("No"), [this, K, bOn]()
		{
			Inputs.Add(K, bOn ? TEXT("0") : TEXT("1"));
			bNeedsRebuild = true;
		}, bOn ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)];
		Add(Box, Row, 4.f);
	};
	Field(TEXT("Hourly wage"), TEXT("wage"), Dollars(Now.wage), TEXT("$ per hour"));
	Field(TEXT("Retirement match"), TEXT("retire"), FString::Printf(TEXT("%.1f"), Now.retirementMatch * 100.0), TEXT("% of pay (0-6)"));
	Toggle(TEXT("Health insurance"), TEXT("insurance"), Now.healthInsurance);
	Field(TEXT("Yearly bonus"), TEXT("bonus"), FString::Printf(TEXT("%.1f"), Now.bonusPct * 100.0), TEXT("% of pay (0-15)"));
	Field(TEXT("Profit share"), TEXT("profit"), FString::Printf(TEXT("%.1f"), Now.profitShare * 100.0), TEXT("% of monthly profit (0-10)"));
	Field(TEXT("Overtime pay"), TEXT("overtime"), FString::Printf(TEXT("%.2f"), Now.overtimeMult), TEXT("x past 40 h (1.5-2.5)"));
	Field(TEXT("Paid days off"), TEXT("daysoff"), FString::FromInt(Now.paidDaysOff), TEXT("per year (0-30)"));
	Field(TEXT("Max hours"), TEXT("maxhours"), FString::FromInt(Now.maxHoursWeek), TEXT("per week (20-50)"));
	Toggle(TEXT("Fixed schedule"), TEXT("fixed"), Now.fixedSchedule);
	Toggle(TEXT("Weekends off"), TEXT("weekends"), Now.weekendsOff);
	if (W)
	{
		const double Hours = FMath::Min(40.0, static_cast<double>(Now.maxHoursWeek));
		const double Yearly = Now.wage * Hours * 52.0 * (1.0 + W->data.economy.payrollLoad) + Now.benefitsPerDay(Hours) * 365.0;
		Add(Box, HintPara(FString::Printf(TEXT("Costs about %s a year at %.0f hours a week, payroll taxes and benefits included (profit share extra)."),
			*MS(gp::toCents(Yearly)), Hours)), 8.f);
	}
	return Box;
}

TSharedRef<SWidget> SGrandPlanRoot::BuildPersonFile()
{
	gp::World* W = Sim();
	gp::Employee* E = W ? W->findEmployee(PersonFile) : nullptr;
	if (!E)
	{
		return SNullWidget::NullWidget;
	}
	const gp::GameData& D = W->data;
	const gp::Id Pid = E->id;
	const bool bCandidate = E->employer == gp::kNoId;
	const bool bAvailable = !bCandidate || E->candidateFor != gp::kNoId;
	const gp::Id BizId = bCandidate ? E->candidateFor : E->employer;
	const gp::Business* B = W->findBusiness(BizId);
	TSharedRef<SVerticalBox> Box = Column();

	// Header: name, role, status, close.
	{
		TSharedRef<SHorizontalBox> Head = HBox();
		TSharedRef<SVerticalBox> Title = Column();
		Title->AddSlot().AutoHeight()[TextLabel(S(E->name), 18, true, FLinearColor::White)];
		Title->AddSlot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
		[
			TextLabel(S(D.roles[static_cast<size_t>(E->role)].name) + (E->specialist ? TEXT(", specialist") : TEXT("")) +
				(!bAvailable ? FString(TEXT(" - no longer available: took another job"))
					: (bCandidate ? FString(TEXT(" - candidate for ")) : FString(TEXT(" - works at "))) + (B ? S(B->name) : FString())), 11, false, GPStyle::Muted)
		];
		Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 14.f, 0.f))
		[
			SNew(SGrandPlanFace).Seed(static_cast<int32>(Pid)).Size(72.f).Mood(static_cast<float>(bCandidate ? 0.55 : E->morale))
		];
		Head->AddSlot().FillWidth(1.f)[Title];
		if (!bCandidate)
		{
			Head->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 16.f, 0.f))
			[
				SNew(SGrandPlanDonut).Size(58.f).Fraction(static_cast<float>(E->morale)).Center(Pct(E->morale))
				.Color(E->morale >= 0.6 ? GPStyle::Good : (E->morale >= 0.4 ? GPStyle::Warn : GPStyle::Bad))
			];
		}
		Head->AddSlot().AutoWidth().VAlign(VAlign_Top)[Btn(TEXT("Close"), [this]()
		{
			PersonFile = gp::kNoId;
			bNeedsRebuild = true;
		}, GPStyle::EButton::Ghost)];
		Add(Box, Head, 0.f);
	}

	TSharedRef<SHorizontalBox> Cols = HBox();

	// Left: what you know.
	{
		TSharedRef<SVerticalBox> Know = Column();
		Add(Know, TraitRow(TEXT("Skill"), E->shownLo, E->shownHi, GPStyle::Accent), 0.f);
		const FLinearColor Colors[gp::kTraitCount] = {GPStyle::Good, GPStyle::Accent, FLinearColor::FromSRGBColor(FColor(170, 130, 255)), GPStyle::Warn,
			FLinearColor::FromSRGBColor(FColor(90, 200, 230))};
		for (int32 T = 0; T < gp::kTraitCount; ++T)
		{
			Add(Know, TraitRow(S(gp::traitName(T)), E->traitLo[static_cast<size_t>(T)], E->traitHi[static_cast<size_t>(T)], Colors[T]), 6.f);
		}
		Add(Know, TextLabel(TEXT("Ambition: ") + (E->ambitionKnown ? AmbitionText(E->ambition) : FString(TEXT("unknown"))), 10, false,
			E->ambitionKnown ? GPStyle::Text : GPStyle::Faint), 10.f);
		Add(Know, TextLabel(bCandidate ? (E->wantsAsked ? FString(TEXT("Pay: see what they told you (notes)")) : FString(TEXT("Pay: ask them, or find out by offering")))
										 : FString::Printf(TEXT("Paid $%.2f/h; the market would pay them about $%.2f/h"), E->wage, E->expectedWage), 10, false, bCandidate ? GPStyle::Faint : GPStyle::Text), 4.f);
		if (bCandidate && bAvailable)
		{
			const int32 Left = E->candidateUntil - W->today();
			Add(Know, TextLabel(Left <= 2 ? FString(TEXT("They have other interviews: they could take another job any day."))
										  : FString(TEXT("Still looking, for now.")), 10, false, Left <= 2 ? GPStyle::Warn : GPStyle::Muted), 4.f);
		}
		FString Wants;
		for (int32 Wt = 1; Wt < gp::kWantCount; ++Wt)
		{
			if (E->wantsKnown & (1u << Wt))
			{
				Wants += (Wants.IsEmpty() ? TEXT("") : TEXT(", ")) + S(gp::wantName(Wt));
			}
		}
		Add(Know, TextLabel(TEXT("Cares about: ") + (Wants.IsEmpty() ? FString(TEXT("ask them")) : Wants), 10, false, Wants.IsEmpty() ? GPStyle::Faint : GPStyle::Text), 4.f);
		FString Checks = FString(E->referencesChecked ? TEXT("References called. ") : TEXT("")) +
			(E->backgroundChecked ? (E->redFlag ? TEXT("Background: RED FLAG. ") : TEXT("Background: clean. "))
								  : (E->backgroundReady >= 0 ? TEXT("Background check due tomorrow. ") : TEXT("")));
		if (!Checks.IsEmpty())
		{
			Add(Know, Para(Checks, E->redFlag && E->backgroundChecked ? GPStyle::Bad : GPStyle::Muted, 10), 4.f);
		}
		if (!bCandidate)
		{
			Add(Know, HintPara(FString::Printf(TEXT("Fatigue %s, loyalty %s, %d absences, with you since %s."), *Pct(E->fatigue), *Pct(E->loyalty), E->absences,
				*S(gp::formatDay(E->hiredDay)))), 6.f);
		}
		// Interview log.
		TSharedRef<SVerticalBox> Log = Column();
		const int32 Start = FMath::Max(0, static_cast<int32>(E->notes.size()) - 12);
		for (int32 N = static_cast<int32>(E->notes.size()) - 1; N >= Start; --N)
		{
			Add(Log, Para(S(E->notes[static_cast<size_t>(N)]), GPStyle::Text, 10), 4.f);
		}
		if (E->notes.empty())
		{
			Add(Log, HintPara(TEXT("Nothing yet. Ask questions to learn who they are.")), 0.f);
		}
		Add(Know, Card(Log, TEXT("Notes"), TEXT("latest first")), 10.f);
		AddFill(Cols, SNew(SBox).WidthOverride(360.f)[Know], 16.f);
	}

	// Middle: interview questions and checks (candidates still available only).
	if (bCandidate && bAvailable)
	{
		TSharedRef<SVerticalBox> Ask = Column();
		// Stacked, not side by side: in one row the second button ran into the Offer column.
		Add(Ask, Btn(TEXT("Call references ") + TimeCost("check_references"), [this, Pid]() { Run(Sim()->checkReferences(Pid)); },
			GPStyle::EButton::Secondary, !E->referencesChecked), 0.f);
		Add(Ask, Btn(TEXT("Background check $60 ") + TimeCost("background_check"), [this, Pid]() { Run(Sim()->backgroundCheck(Pid)); },
			GPStyle::EButton::Secondary, !E->backgroundChecked && E->backgroundReady < 0), 6.f);
		Add(Ask, Btn(TEXT("Ask what they're after (10 min)"), [this, Pid]() { Run(Sim()->askWhatTheyWant(Pid)); }, GPStyle::EButton::Secondary, !E->wantsAsked), 6.f);
		const int32 MinutesLeft = E->interviewDay == W->today() || E->interviewDay < 0 ? E->interviewLeft : FMath::Max(15, E->interviewLeft - 10);
		Add(Ask, TextLabel(FString::Printf(TEXT("They can give you about %d more minutes today."), MinutesLeft), 10, false, MinutesLeft < 15 ? GPStyle::Warn : GPStyle::Muted), 6.f);
		FString LastTopic;
		for (int32 Q = 0; Q < static_cast<int32>(D.interviewQuestions.size()) && Q < 64; ++Q)
		{
			const gp::InterviewQuestion& Qd = D.interviewQuestions[static_cast<size_t>(Q)];
			const FString Topic = S(Qd.topic);
			if (Topic != LastTopic)
			{
				Add(Ask, Caption(TopicTitle(Topic)), 10.f);
				LastTopic = Topic;
			}
			const bool bAsked = (E->asked & (uint64(1) << Q)) != 0;
			TSharedRef<SHorizontalBox> Row = HBox();
			Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Para(S(Qd.text), bAsked ? GPStyle::Faint : GPStyle::Text, 10)];
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8.f, 0.f, 0.f, 0.f))
			[
				Btn(bAsked ? TEXT("Asked") : FString::Printf(TEXT("Ask (%d min)"), Qd.minutes), [this, Pid, Q]() { Run(Sim()->askQuestion(Pid, Q)); },
					GPStyle::EButton::Ghost, !bAsked)
			];
			Add(Ask, Row, 3.f);
		}
		AddFill(Cols, Card(Ask, TEXT("Interview"), TEXT("pick your questions: there is not time for all of them")), 16.f);
	}

	// Right: the offer or the contract.
	{
		const FString Prefix = FString::Printf(TEXT("terms_%d_"), Pid);
		gp::JobTerms Defaults = E->terms;
		if (bCandidate)
		{
			// Everything starts at zero: you build the offer yourself.
			Defaults = gp::JobTerms();
			Defaults.wage = 0.0;
			Defaults.maxHoursWeek = 0;
		}
		if (!bCandidate)
		{
			Defaults.wage = E->wage;
		}
		TSharedRef<SVerticalBox> Offer = Column();
		if (B && B->unionized)
		{
			Add(Offer, Para(FString::Printf(TEXT("Union shop: the agreement sets at least $%.2f/h, %d paid days off and insurance."), B->unionTerms.wage,
				B->unionTerms.paidDaysOff), GPStyle::Warn, 10), 0.f);
		}
		Add(Offer, BuildTermsEditor(Prefix, Defaults), 4.f);
		if (bCandidate)
		{
			if (!E->lastAnswer.empty())
			{
				Add(Offer, Para(TEXT("Their answer: ") + S(E->lastAnswer), GPStyle::Warn, 11), 8.f);
			}
			if (bAvailable)
			{
				const FString Mood = E->goodwill > 0.6 ? TEXT("Relaxed: happy to talk terms.") : (E->goodwill > 0.3 ? TEXT("Getting tired of the back and forth.") : TEXT("Glancing at the door."));
				Add(Offer, Para(Mood, E->goodwill > 0.3 ? GPStyle::Muted : GPStyle::Bad, 10), 4.f);
				Add(Offer, HintPara(TEXT("Some people are stuck on their number; others trade pay for perks. Nobody takes a wage they cannot live on.")), 4.f);
			}
			TSharedRef<SHorizontalBox> Buttons = HBox();
			AddRow(Buttons, Btn(TEXT("Make the offer ") + TimeCost("negotiate"), [this, BizId, Pid, Prefix, Defaults]()
			{
				const gp::CommandResult R = Sim()->makeOffer(BizId, Pid, ReadTerms(Prefix, Defaults));
				Run(R);
				const gp::Employee* After = Sim()->findEmployee(Pid);
				if (After && After->employer != gp::kNoId)
				{
					PersonFile = gp::kNoId; // hired: close the file
				}
			}, GPStyle::EButton::Primary, bAvailable));
			AddRow(Buttons, Btn(TEXT("Reset"), [this, Prefix]()
			{
				TArray<FString> Keys;
				Inputs.GetKeys(Keys);
				for (const FString& K : Keys)
				{
					if (K.StartsWith(Prefix)) Inputs.Remove(K);
				}
				bNeedsRebuild = true;
			}, GPStyle::EButton::Ghost));
			Add(Offer, Buttons, 10.f);
			AddFill(Cols, Card(Offer, TEXT("Offer"), TEXT("they weigh pay and benefits by what they care about")), 0.f);
		}
		else
		{
			Add(Offer, Btn(TEXT("Change their terms ") + TimeCost("set_wage"), [this, Pid, Prefix, Defaults]()
			{
				Run(Sim()->changeTerms(Pid, ReadTerms(Prefix, Defaults)));
			}, GPStyle::EButton::Primary), 10.f);
			Add(Offer, HintPara(TEXT("Raising pay or adding benefits lifts morale and loyalty; cutting them hurts more than you would think.")), 6.f);
			// Position: staff, shift lead (organises the crew on their shift), manager (runs the weekly schedule).
			Add(Offer, Caption(FString::Printf(TEXT("Position: %s"), *S(gp::rankName(E->rank)))), 14.f);
			TSharedRef<SHorizontalBox> Ranks = HBox();
			for (int32 Rk = 0; Rk <= 2; ++Rk)
			{
				if (Rk == E->rank) continue;
				AddRow(Ranks, Btn((Rk > E->rank ? TEXT("Offer ") : TEXT("Move back to ")) + S(gp::rankName(Rk)) + (Rk > E->rank ? TEXT(" with the terms above") : TEXT("")),
					[this, Pid, Rk, Prefix, Defaults]() { Run(Rk > Sim()->findEmployee(Pid)->rank ? Sim()->offerPromotion(Pid, Rk, ReadTerms(Prefix, Defaults)) : Sim()->promote(Pid, Rk)); },
					Rk > E->rank ? GPStyle::EButton::Secondary : GPStyle::EButton::Ghost));
			}
			Add(Offer, Ranks, 6.f);
			Add(Offer, HintPara(TEXT("A promotion is a new contract: set the terms above, then offer the position. They expect more for more responsibility. Ambitious people want to move up; holding them back costs morale.")), 4.f);
			AddFill(Cols, Card(Offer, TEXT("Contract"), TEXT("their current terms")), 0.f);
		}
	}
	Add(Box, Cols, 16.f);
	return Box;
}

TSharedRef<SWidget> SGrandPlanRoot::BuildShiftPlanner(const gp::Business& B)
{
	gp::World* W = Sim();
	const gp::Id Id = B.id;
	TSharedRef<SVerticalBox> Shift = Column();
	if (B.ownerShiftStart >= 0)
	{
		Add(Shift, Para(FString::Printf(TEXT("You are on today's roster from %s to %s: %s."), *HourText(B.ownerShiftStart), *HourText(B.ownerShiftEnd),
			*S(gp::ownerRoleName(B.ownerRole))), GPStyle::Good), 0.f);
		return Shift;
	}
	const int32 Weekday = gp::weekdayOf(W->today());
	const FString StartKey = FString::Printf(TEXT("owner_start_%d"), Id);
	const FString EndKey = FString::Printf(TEXT("owner_end_%d"), Id);
	const int32 DefStart = B.openHour[static_cast<size_t>(Weekday)];
	const int32 StartH = Inputs.Contains(StartKey) ? static_cast<int32>(InputNumber(StartKey)) : DefStart;
	const int32 EndH = Inputs.Contains(EndKey) ? static_cast<int32>(InputNumber(EndKey)) : FMath::Min(24, DefStart + 4);

	// Role chips.
	TSharedRef<SWrapBox> Roles = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 6.f));
	for (int32 R = 0; R < gp::kOwnerRoleCount; ++R)
	{
		Roles->AddSlot()[Btn(S(gp::ownerRoleName(R)), [this, R]()
		{
			OwnerRolePick = R;
			bNeedsRebuild = true;
		}, OwnerRolePick == R ? GPStyle::EButton::ChipActive : GPStyle::EButton::Chip)];
	}
	Add(Shift, Roles, 0.f);

	TSharedRef<SHorizontalBox> Row2 = HBox();
	AddRow(Row2, TextLabel(TEXT("From"), 11, false, GPStyle::Muted));
	AddRow(Row2, Input(StartKey, FString::FromInt(StartH), 50.f));
	AddRow(Row2, TextLabel(TEXT("to"), 11, false, GPStyle::Muted));
	AddRow(Row2, Input(EndKey, FString::FromInt(EndH), 50.f));
	AddRow(Row2, Btn(TEXT("Preview"), [this]() { bNeedsRebuild = true; }, GPStyle::EButton::Ghost));
	Add(Shift, Row2, 10.f);

	const gp::ShiftPreview P = W->previewShift(Id, StartH, EndH, OwnerRolePick);
	TArray<TSharedRef<SWidget>> Tiles;
	Tiles.Add(Tile(TEXT("Customers expected"), Num(P.customers), FString::Printf(TEXT("%d staff on at the peak"), P.staffOnShift)));
	Tiles.Add(Tile(TEXT("Turned away"), Num(P.lostWith), FString::Printf(TEXT("%s without you"), *Num(P.lostWithout)),
		GPStyle::Muted, P.lostWith < P.lostWithout ? GPStyle::Good : GPStyle::Text));
	Tiles.Add(Tile(TEXT("Your time"), FString::Printf(TEXT("%dh"), P.minutes / 60), FString::Printf(TEXT("%dh %02dm left today"), W->minutesLeft() / 60, W->minutesLeft() % 60)));
	Add(Shift, TileRow(Tiles), 10.f);
	Add(Shift, HintPara(S(P.note)), 6.f);
	const int32 Role = OwnerRolePick;
	Add(Shift, Btn(TEXT("Work this shift"), [this, Id, StartKey, EndKey, Role, StartH, EndH]()
	{
		Run(Sim()->workShiftAs(Id, StartH, EndH, Role));
		Inputs.Remove(StartKey);
		Inputs.Remove(EndKey);
	}, GPStyle::EButton::Primary, P.minutes > 0 && P.minutes <= W->minutesLeft()), 10.f);
	return Shift;
}
