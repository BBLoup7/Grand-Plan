// The Grand Plan desktop: a navigation sidebar, a top bar (date, hours left, time to midnight,
// cash, credit, rates), the current screen in the middle and a side panel with messages,
// decisions and news. Screens are rebuilt from the simulation state whenever something changes.
#pragma once

#include "CoreMinimal.h"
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
	Growth,
	Deals,
	Market,
	Directory,
	Economy,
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

	// Screens (SGrandPlanRoot.cpp)
	TSharedRef<SWidget> BuildScreen();
	TSharedRef<SWidget> BuildBriefing();
	TSharedRef<SWidget> BuildPlanFirstBusiness();
	TSharedRef<SWidget> BuildBusiness();
	TSharedRef<SWidget> BuildProducts();
	TSharedRef<SWidget> BuildStaff();
	TSharedRef<SWidget> BuildFinance();
	TSharedRef<SWidget> BuildBanking();
	TSharedRef<SWidget> BuildMoneyPanel();
	TSharedRef<SWidget> BuildAssetsPanel(const gp::Business& B);
	TSharedRef<SWidget> BuildSpotReport(int32 Type, gp::Id Space, bool bCompact);
	TSharedRef<SWidget> BuildMarketing();
	TSharedRef<SWidget> BuildCity();
	TSharedRef<SWidget> BuildInbox();
	TSharedRef<SWidget> BuildNews();
	TSharedRef<SWidget> BuildDev();
	TSharedRef<SWidget> BuildNoBusiness();
	TSharedRef<SWidget> BuildBusinessPicker();

	// World screens (SGrandPlanWorldScreens.cpp)
	TSharedRef<SWidget> BuildMarket();
	TSharedRef<SWidget> BuildDirectory();
	TSharedRef<SWidget> BuildEconomy();
	TSharedRef<SWidget> BuildScoutReport(const gp::Business& B, const gp::ScoutReport& Report) const;
	// Management (SGrandPlanManageScreens.cpp)
	TSharedRef<SWidget> BuildCashPanel(const gp::Business& B);
	TSharedRef<SWidget> BuildBillsCard(const gp::Business& B);
	TSharedRef<SWidget> BuildCostsCard(const gp::Statement& St);
	TSharedRef<SWidget> BuildStaffManagePanel(const gp::Business& B);
	TSharedRef<SWidget> BuildStaffDevelopPanel(const gp::Business& B);
	TSharedRef<SWidget> BuildDemographicsPanel(const gp::Business& B);
	TSharedRef<SWidget> BuildNichePanel(const gp::Business& B);
	TSharedRef<SWidget> BuildContractsPanel(const gp::Business& B);
	TSharedRef<SWidget> BuildGrowth();
	TSharedRef<SWidget> BuildDeals();
	// People (SGrandPlanPeopleScreens.cpp)
	TSharedRef<SWidget> BuildPersonFile();
	TSharedRef<SWidget> BuildTermsEditor(const FString& Prefix, const gp::JobTerms& Defaults);
	TSharedRef<SWidget> BuildShiftPlanner(const gp::Business& B);
	gp::JobTerms ReadTerms(const FString& Prefix, const gp::JobTerms& Defaults) const;

	// Helpers
	gp::World* Sim() const;
	gp::Business* Selected() const;
	void Run(const gp::CommandResult& Result);
	TSharedRef<SWidget> Text(const FString& Value, int32 Size = 11, bool bBold = false, FLinearColor Color = FLinearColor(0.9f, 0.92f, 0.95f)) const;
	TSharedRef<SWidget> Heading(const FString& Value, const FString& Subtitle = FString()) const;
	TSharedRef<SWidget> Button(const FString& Label, TFunction<void()> OnClick, bool bEnabled = true) const;
	TSharedRef<SWidget> PrimaryButton(const FString& Label, TFunction<void()> OnClick, bool bEnabled = true) const;
	TSharedRef<SWidget> Input(const FString& Key, const FString& Default, float Width = 80.f);
	TSharedRef<SWidget> Panel(TSharedRef<SWidget> Content, const FString& Title = FString(), const FString& Hint = FString()) const;
	FString InputValue(const FString& Key) const;
	double InputNumber(const FString& Key) const;
	FString TimeCost(const char* ActionId, bool bViaAssistant = false) const;

	TWeakObjectPtr<UGrandPlanSimSubsystem> SimSubsystem;
	TSharedPtr<SBox> ContentArea;
	TSharedPtr<SBox> SideArea;
	TSharedPtr<SBox> MenuArea;
	TSharedPtr<SBox> PopupArea;
	TSharedPtr<SBox> MainMenuArea;
	bool bMainMenu = true;          // the title screen shows first
	bool bConfirmNewCity = false;
	TSharedRef<SWidget> BuildMainMenu();
	// A short toast at the bottom of the screen after every action, so a click always answers.
	FString ToastText;
	double ToastUntil = 0.0;
	bool bToastFailed = false;
	TSharedPtr<class SScrollBox> MainScroll;
	EGrandPlanScreen ScrolledScreen = EGrandPlanScreen::Briefing;
	gp::Id PersonFile = gp::kNoId;  // the person whose file is open in the popup
	int32 OwnerRolePick = 0;        // role chosen for the owner's next shift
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

	// Directory filters
	int32 DirType = -1;      // -1 = every industry
	int32 DirDistrict = -1;  // -1 = every district
	int32 DirSort = 0;       // 0 sales, 1 rating, 2 newest, 3 name
	bool bDirForSaleOnly = false;
	gp::Id DirOpen = gp::kNoId; // the business whose details are shown
};
