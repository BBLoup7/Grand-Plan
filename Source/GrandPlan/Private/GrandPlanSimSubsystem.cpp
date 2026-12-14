#include "GrandPlanSimSubsystem.h"

#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogGrandPlan, Log, All);

namespace
{
	std::string ToStd(const FString& Text)
	{
		return std::string(TCHAR_TO_UTF8(*Text));
	}

	FString FromStd(const std::string& Text)
	{
		return FString(UTF8_TO_TCHAR(Text.c_str()));
	}
}

void UGrandPlanSimSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	std::string Error;
	if (!Data.loadFromDirectory(ToStd(DataDirectory()), Error))
	{
		StartupError = FString::Printf(TEXT("Could not load the economy tables: %s"), *FromStd(Error));
		UE_LOG(LogGrandPlan, Error, TEXT("%s"), *StartupError);
		return;
	}

	TSharedPtr<gp::World> Loaded = MakeShared<gp::World>();
	if (IFileManager::Get().FileExists(*SavePath()))
	{
		if (!Loaded->loadFromFile(Data, ToStd(SavePath()), Error))
		{
			// Keep the broken file for inspection and start fresh.
			const FString Backup = SavePath() + TEXT(".broken");
			IFileManager::Get().Move(*Backup, *SavePath(), true);
			UE_LOG(LogGrandPlan, Warning, TEXT("Save could not be loaded (%s). Moved to %s."), *FromStd(Error), *Backup);
			Loaded.Reset();
		}
	}
	else
	{
		Loaded.Reset();
	}

	if (Loaded.IsValid())
	{
		SimWorld = Loaded;
		const int32 Missed = SimWorld->catchUpTo(RealToday());
		if (Missed > 0)
		{
			LastMessage = FString::Printf(TEXT("While you were away, %d midnight run%s took place."), Missed, Missed == 1 ? TEXT("") : TEXT("s"));
			SaveNow();
		}
	}
	else
	{
		StartNewWorld();
	}

	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UGrandPlanSimSubsystem::TickClock), 5.0f);
}

void UGrandPlanSimSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
	if (SimWorld.IsValid())
	{
		SaveNow();
	}
	SimWorld.Reset();
	Super::Deinitialize();
}

void UGrandPlanSimSubsystem::ReportCommand(const gp::CommandResult& Result)
{
	LastMessage = FromStd(Result.message);
	bLastFailed = !Result.ok;
	if (Result.ok)
	{
		bDirty = true;
	}
}

FTimespan UGrandPlanSimSubsystem::TimeUntilMidnight() const
{
	const FDateTime Now = FDateTime::Now();
	const FDateTime Midnight = Now.GetDate() + FTimespan::FromDays(1.0);
	return Midnight - Now;
}

void UGrandPlanSimSubsystem::SaveNow()
{
	if (!SimWorld.IsValid())
	{
		return;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(SavePath()), true);
	std::string Error;
	if (!SimWorld->saveToFile(ToStd(SavePath()), Error))
	{
		UE_LOG(LogGrandPlan, Error, TEXT("Save failed: %s"), *FromStd(Error));
		return;
	}
	bDirty = false;
	SecondsSinceSave = 0.0;
}

void UGrandPlanSimSubsystem::StartNewWorld()
{
	TSharedPtr<gp::World> Fresh = MakeShared<gp::World>();
	std::string Error;
	const std::uint64_t Seed = static_cast<std::uint64_t>(FDateTime::Now().GetTicks());
	if (!Fresh->create(Data, Seed, RealToday(), Error))
	{
		StartupError = FString::Printf(TEXT("Could not create the city: %s"), *FromStd(Error));
		UE_LOG(LogGrandPlan, Error, TEXT("%s"), *StartupError);
		return;
	}
	SimWorld = Fresh;
	LastMessage = TEXT("A new city is ready. Plan your first business to begin.");
	bLastFailed = false;
	SaveNow();
	OnWorldChanged.Broadcast();
}

void UGrandPlanSimSubsystem::DevRunMidnights(int32 Count)
{
	if (!SimWorld.IsValid() || !DevControlsEnabled())
	{
		return;
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		SimWorld->runMidnight();
	}
	LastMessage = FString::Printf(TEXT("Dev: ran %d midnight%s. The world is now ahead of the real calendar and waits for it."), Count, Count == 1 ? TEXT("") : TEXT("s"));
	bLastFailed = false;
	SaveNow();
	OnWorldChanged.Broadcast();
}

bool UGrandPlanSimSubsystem::DevControlsEnabled() const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	return true;
#endif
}

bool UGrandPlanSimSubsystem::TickClock(float DeltaSeconds)
{
	if (!SimWorld.IsValid())
	{
		return true;
	}
	SecondsSinceSave += DeltaSeconds;
	const int32 Ran = SimWorld->catchUpTo(RealToday());
	if (Ran > 0)
	{
		LastMessage = TEXT("Midnight: the day has been simulated. Read your results in the morning briefing.");
		bLastFailed = false;
		SaveNow();
		OnWorldChanged.Broadcast();
	}
	else if (bDirty && SecondsSinceSave > 60.0)
	{
		SaveNow();
	}
	return true;
}

gp::Day UGrandPlanSimSubsystem::RealToday() const
{
	const FDateTime Now = FDateTime::Now();
	return gp::makeDay(Now.GetYear(), Now.GetMonth(), Now.GetDay());
}

FString UGrandPlanSimSubsystem::SavePath() const
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("GrandPlan") / TEXT("World.sav"));
}

FString UGrandPlanSimSubsystem::DataDirectory() const
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Data"));
}
