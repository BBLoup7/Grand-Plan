#include "GrandPlanSimSubsystem.h"

#include "Components/AudioComponent.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Sound/SoundWaveProcedural.h"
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
	PlayerBankruptSeen = -1;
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
	{
		// A sad trombone when one of your businesses goes under overnight.
		int32 Broke = 0;
		for (const gp::Business& B : SimWorld->businesses)
		{
			Broke += (B.playerOwned && B.state == gp::BizState::Bankrupt) ? 1 : 0;
		}
		if (PlayerBankruptSeen >= 0 && Broke > PlayerBankruptSeen)
		{
			PlaySfx(TEXT("bankrupt"));
		}
		PlayerBankruptSeen = Broke;
	}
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
	FeedMusic();
	if (PlayerBankruptSeen < 0)
	{
		PlayerBankruptSeen = 0;
		for (const gp::Business& B : SimWorld->businesses)
		{
			PlayerBankruptSeen += (B.playerOwned && B.state == gp::BizState::Bankrupt) ? 1 : 0;
		}
	}
	const int32 Ran = SimWorld->catchUpTo(RealToday());
	if (Ran > 0)
	{
		LastMessage = TEXT("Midnight: the day has been simulated. Read your results in the morning briefing.");
		bLastFailed = false;
		{
			// A sad trombone when one of your businesses goes under overnight.
			int32 Broke = 0;
			for (const gp::Business& B : SimWorld->businesses)
			{
				Broke += (B.playerOwned && B.state == gp::BizState::Bankrupt) ? 1 : 0;
			}
			if (PlayerBankruptSeen >= 0 && Broke > PlayerBankruptSeen)
			{
				PlaySfx(TEXT("bankrupt"));
			}
			PlayerBankruptSeen = Broke;
		}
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

// ---- Music ------------------------------------------------------------------------------

namespace
{
	// Reads a 16-bit PCM WAV: the sample data, its rate and channel count.
	bool ReadWav(const TArray<uint8>& Bytes, TArray<uint8>& OutPcm, int32& OutRate, int32& OutChannels)
	{
		if (Bytes.Num() < 44 || FMemory::Memcmp(Bytes.GetData(), "RIFF", 4) != 0 || FMemory::Memcmp(Bytes.GetData() + 8, "WAVE", 4) != 0)
		{
			return false;
		}
		int32 Pos = 12;
		bool bFmt = false;
		while (Pos + 8 <= Bytes.Num())
		{
			const uint8* Chunk = Bytes.GetData() + Pos;
			const int32 Size = static_cast<int32>(Chunk[4] | (Chunk[5] << 8) | (Chunk[6] << 16) | (Chunk[7] << 24));
			if (Size < 0 || Pos + 8 + Size > Bytes.Num())
			{
				return false;
			}
			if (FMemory::Memcmp(Chunk, "fmt ", 4) == 0 && Size >= 16)
			{
				OutChannels = Chunk[10] | (Chunk[11] << 8);
				OutRate = static_cast<int32>(Chunk[12] | (Chunk[13] << 8) | (Chunk[14] << 16) | (Chunk[15] << 24));
				bFmt = (Chunk[22] | (Chunk[23] << 8)) == 16;
			}
			else if (FMemory::Memcmp(Chunk, "data", 4) == 0)
			{
				OutPcm.Append(Chunk + 8, Size);
				return bFmt && OutPcm.Num() > 0;
			}
			Pos += 8 + Size + (Size & 1);
		}
		return false;
	}
}

void UGrandPlanSimSubsystem::StartMusic(UObject* WorldContext)
{
	if (MusicComponent || !WorldContext)
	{
		return;
	}
	SoundContext = WorldContext;
	{
		// Sound effects share the music's reader; each plays on its own short-lived stream.
		TArray<FString> SfxFiles;
		const FString SfxDir = FPaths::ProjectContentDir() / TEXT("Sfx");
		IFileManager::Get().FindFiles(SfxFiles, *(SfxDir / TEXT("*.wav")), true, false);
		for (const FString& File : SfxFiles)
		{
			TArray<uint8> Bytes;
			TArray<uint8> Pcm;
			int32 Rate = 0;
			int32 Channels = 0;
			if (FFileHelper::LoadFileToArray(Bytes, *(SfxDir / File)) && ReadWav(Bytes, Pcm, Rate, Channels) && Rate == 22050 && Channels == 1)
			{
				Sfx.Add(FPaths::GetBaseFilename(File), MoveTemp(Pcm));
			}
		}
		GConfig->GetBool(TEXT("GrandPlan"), TEXT("Sfx"), bSfxOn, GGameUserSettingsIni);
	}
	TArray<FString> Files;
	const FString Dir = FPaths::ProjectContentDir() / TEXT("Music");
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.wav")), true, false);
	Files.Sort();
	for (const FString& File : Files)
	{
		TArray<uint8> Bytes;
		TArray<uint8> Pcm;
		int32 Rate = 0;
		int32 Channels = 0;
		if (FFileHelper::LoadFileToArray(Bytes, *(Dir / File)) && ReadWav(Bytes, Pcm, Rate, Channels))
		{
			// All tracks share one stream, so they must share a format; the first one sets it.
			if (MusicTracks.Num() == 0)
			{
				MusicRate = Rate;
				MusicChannels = Channels;
			}
			if (Rate == MusicRate && Channels == MusicChannels)
			{
				MusicTracks.Add(MoveTemp(Pcm));
				MusicNames.Add(FPaths::GetBaseFilename(File).Replace(TEXT("_"), TEXT(" ")));
			}
		}
	}
	if (MusicTracks.Num() == 0)
	{
		return;
	}
	GConfig->GetBool(TEXT("GrandPlan"), TEXT("Music"), bMusicOn, GGameUserSettingsIni);
	MusicWave = NewObject<USoundWaveProcedural>(this);
	MusicWave->SetSampleRate(MusicRate);
	MusicWave->NumChannels = MusicChannels;
	MusicWave->Duration = INDEFINITELY_LOOPING_DURATION;
	MusicWave->SoundGroup = SOUNDGROUP_Music;
	MusicWave->bLooping = false;
	MusicIndex = FMath::RandRange(0, MusicTracks.Num() - 1);
	QueueTrack(MusicIndex);
	MusicComponent = UGameplayStatics::CreateSound2D(WorldContext, MusicWave, bMusicOn ? 0.35f : 0.f, 1.f, 0.f, nullptr, true, false);
	if (MusicComponent)
	{
		MusicComponent->Play();
	}
}

void UGrandPlanSimSubsystem::QueueTrack(int32 Index)
{
	if (!MusicWave || MusicTracks.Num() == 0)
	{
		return;
	}
	const TArray<uint8>& Pcm = MusicTracks[((Index % MusicTracks.Num()) + MusicTracks.Num()) % MusicTracks.Num()];
	MusicWave->QueueAudio(Pcm.GetData(), Pcm.Num());
}

void UGrandPlanSimSubsystem::FeedMusic()
{
	if (!MusicWave || MusicTracks.Num() == 0)
	{
		return;
	}
	// Keep at least 20 seconds queued; when a track's worth has played, the next one is on.
	const int32 BytesPerSecond = MusicRate * MusicChannels * 2;
	const int32 Left = MusicWave->GetAvailableAudioByteCount();
	if (Left < BytesPerSecond * 20)
	{
		++MusicIndex;
		QueueTrack(MusicIndex);
	}
}

void UGrandPlanSimSubsystem::PlaySfx(const FString& Name)
{
	const TArray<uint8>* Pcm = Sfx.Find(Name);
	UObject* Ctx = SoundContext.Get();
	if (!bSfxOn || !Pcm || !Ctx)
	{
		return;
	}
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(22050);
	Wave->NumChannels = 1;
	Wave->Duration = static_cast<float>(Pcm->Num()) / (22050.f * 2.f);
	Wave->SoundGroup = SOUNDGROUP_Effects;
	Wave->bLooping = false;
	Wave->QueueAudio(Pcm->GetData(), Pcm->Num());
	UGameplayStatics::PlaySound2D(Ctx, Wave, 0.55f);
}

void UGrandPlanSimSubsystem::SetSfxOn(bool bOn)
{
	bSfxOn = bOn;
	GConfig->SetBool(TEXT("GrandPlan"), TEXT("Sfx"), bSfxOn, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UGrandPlanSimSubsystem::SetMusicOn(bool bOn)
{
	bMusicOn = bOn;
	GConfig->SetBool(TEXT("GrandPlan"), TEXT("Music"), bMusicOn, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	if (MusicComponent)
	{
		MusicComponent->SetVolumeMultiplier(bMusicOn ? 0.35f : 0.f);
	}
}

void UGrandPlanSimSubsystem::NextTrack()
{
	if (!MusicWave || MusicTracks.Num() == 0)
	{
		return;
	}
	MusicWave->ResetAudio();
	++MusicIndex;
	QueueTrack(MusicIndex);
}

FString UGrandPlanSimSubsystem::CurrentTrackName() const
{
	return MusicNames.Num() > 0 ? MusicNames[((MusicIndex % MusicNames.Num()) + MusicNames.Num()) % MusicNames.Num()] : FString();
}
