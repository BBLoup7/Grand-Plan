// Owns the simulated world for the whole game session.
// - Loads the economy tables from Content/Data and the save from Saved/GrandPlan.
// - Runs every missed midnight when the game starts (catch-up), then checks the real
//   clock every few seconds and runs the midnight simulation when the date changes.
// - Saves after each midnight run, every minute when something changed, and on exit.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "GrandPlanSim/World.h"

#include "GrandPlanSimSubsystem.generated.h"

UCLASS()
class GRANDPLAN_API UGrandPlanSimSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** True once the data loaded and a world exists. */
	bool IsReady() const { return SimWorld.IsValid(); }
	/** Why the world could not start (missing data files, broken save). */
	const FString& GetStartupError() const { return StartupError; }

	gp::World& GetSim() { return *SimWorld; }
	const gp::World& GetSim() const { return *SimWorld; }

	/** Call after every player command: stores the message for the UI and marks the world for saving. */
	void ReportCommand(const gp::CommandResult& Result);
	const FString& GetLastMessage() const { return LastMessage; }
	bool LastCommandFailed() const { return bLastFailed; }

	/** Real time left until the midnight run. */
	FTimespan TimeUntilMidnight() const;

	/** Fired after a midnight run or a new world, so the UI rebuilds. */
	FSimpleMulticastDelegate OnWorldChanged;

	void SaveNow();
	void StartNewWorld();

	/** Development builds only: run the midnight simulation now, N times in a row. */
	void DevRunMidnights(int32 Count);
	bool DevControlsEnabled() const;

private:
	bool TickClock(float DeltaSeconds);
	gp::Day RealToday() const;
	FString SavePath() const;
	FString DataDirectory() const;

	gp::GameData Data;
	TSharedPtr<gp::World> SimWorld;
	FTSTicker::FDelegateHandle TickerHandle;
	FString StartupError;
	FString LastMessage;
	bool bLastFailed = false;
	bool bDirty = false;
	double SecondsSinceSave = 0.0;
};
