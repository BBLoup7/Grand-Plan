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

	/** Background music: original chill loops from Content/Music, played one after another. */
	void StartMusic(UObject* WorldContext);
	void SetMusicOn(bool bOn);
	bool IsMusicOn() const { return bMusicOn; }
	void NextTrack();
	FString CurrentTrackName() const;

	/** Short original sound effects from Content/Sfx: click, cash, hire, sale, open, error, bankrupt. */
	void PlaySfx(const FString& Name);
	void SetSfxOn(bool bOn);
	bool IsSfxOn() const { return bSfxOn; }

	/** Development builds only: run the midnight simulation now, N times in a row. */
	void DevRunMidnights(int32 Count);
	bool DevControlsEnabled() const;

private:
	bool TickClock(float DeltaSeconds);
	void FeedMusic();
	void QueueTrack(int32 Index);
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

	UPROPERTY()
	TObjectPtr<class USoundWaveProcedural> MusicWave;
	UPROPERTY()
	TObjectPtr<class UAudioComponent> MusicComponent;
	TArray<TArray<uint8>> MusicTracks;
	TArray<FString> MusicNames;
	int32 MusicIndex = 0;      // the track playing now
	int32 MusicRate = 22050;
	int32 MusicChannels = 1;
	bool bMusicOn = true;
	bool bSfxOn = true;
	TMap<FString, TArray<uint8>> Sfx;
	TWeakObjectPtr<UObject> SoundContext;
	int32 PlayerBankruptSeen = -1;
};
