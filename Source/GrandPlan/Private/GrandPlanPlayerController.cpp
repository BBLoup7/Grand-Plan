#include "GrandPlanPlayerController.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GrandPlanSimSubsystem.h"
#include "UI/SGrandPlanRoot.h"

void AGrandPlanPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController() || !GEngine || !GEngine->GameViewport)
	{
		return;
	}
	UGrandPlanSimSubsystem* Sim = GetGameInstance() ? GetGameInstance()->GetSubsystem<UGrandPlanSimSubsystem>() : nullptr;
	if (!Sim)
	{
		return;
	}
	Sim->StartMusic(this);
	SAssignNew(Root, SGrandPlanRoot).Sim(Sim);
	GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), 10);

	bShowMouseCursor = true;
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(Root);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
}

void AGrandPlanPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Root.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Root.ToSharedRef());
	}
	Root.Reset();
	Super::EndPlay(EndPlayReason);
}
