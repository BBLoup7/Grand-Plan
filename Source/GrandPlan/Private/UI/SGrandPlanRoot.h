// The Grand Plan desktop: top bar (date, hours left, time to midnight, cash), a menu of
// screens on the left, the current screen in the middle and the inbox strip on the right.
// Screens are rebuilt from the simulation state whenever something changes.
#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateColorBrush.h"
#include "Widgets/SCompoundWidget.h"

#include "GrandPlanSim/World.h"

class UGrandPlanSimSubsystem;
class SBox;
class SVerticalBox;

enum class EGrandPlanScreen : uint8
{
	Briefing,
	Business,
	Products,
	Staff,
	Finance,
	Banking,
	Marketing,
	City,
	Inbox,
	News,
	Dev
};

class SGrandPlanRoot : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SGrandPlanRoot) {}
		SLATE_ARGUMENT(UGrandPlanSimSubsystem*, Sim)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SGrandPlanRoot() override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }

private:
	// Layout
	TSharedRef<SWidget> BuildTopBar();
	TSharedRef<SWidget> BuildMenu();
	TSharedRef<SWidget> BuildSidePanel();
	void Rebuild();
	void Go(EGrandPlanScreen Screen);

	// Screens
	TSharedRef<SWidget> BuildScreen();
	TSharedRef<SWidget> BuildBriefing();
	TSharedRef<SWidget> BuildPlanFirstBusiness();
	TSharedRef<SWidget> BuildBusiness();
	TSharedRef<SWidget> BuildProducts();
	TSharedRef<SWidget> BuildStaff();
	TSharedRef<SWidget> BuildFinance();
	TSharedRef<SWidget> BuildBanking();
	TSharedRef<SWidget> BuildMarketing();
	TSharedRef<SWidget> BuildCity();
	TSharedRef<SWidget> BuildInbox();
	TSharedRef<SWidget> BuildNews();
	TSharedRef<SWidget> BuildDev();
	TSharedRef<SWidget> BuildNoBusiness();
	TSharedRef<SWidget> BuildBusinessPicker();

	// Helpers
	gp::World* Sim() const;
	gp::Business* Selected() const;
	void Run(const gp::CommandResult& Result);
	TSharedRef<SWidget> Text(const FString& Value, int32 Size = 11, bool bBold = false, FLinearColor Color = FLinearColor(0.86f, 0.88f, 0.92f)) const;
	TSharedRef<SWidget> Heading(const FString& Value) const;
	TSharedRef<SWidget> Button(const FString& Label, TFunction<void()> OnClick, bool bEnabled = true) const;
	TSharedRef<SWidget> Input(const FString& Key, const FString& Default, float Width = 80.f);
	TSharedRef<SWidget> Panel(TSharedRef<SWidget> Content) const;
	FString InputValue(const FString& Key) const;
	double InputNumber(const FString& Key) const;
	FString TimeCost(const char* ActionId, bool bViaAssistant = false) const;

	TWeakObjectPtr<UGrandPlanSimSubsystem> SimSubsystem;
	TSharedPtr<SBox> ContentArea;
	TSharedPtr<SBox> SideArea;
	EGrandPlanScreen Screen = EGrandPlanScreen::Briefing;
	gp::Id SelectedBusiness = gp::kNoId;
	TMap<FString, FString> Inputs;
	bool bNeedsRebuild = false;
	bool bUseAssistant = false;
	FDelegateHandle WorldChangedHandle;

	// First-business planner state
	int32 PlanType = 0;
	int32 PlanDistrict = -1;
	gp::Id PlanSpace = gp::kNoId;
	int32 PlanTier = 2;

	FSlateColorBrush Fill = FSlateColorBrush(FLinearColor::White);
};
