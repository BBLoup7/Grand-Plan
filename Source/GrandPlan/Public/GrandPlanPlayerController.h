// Shows the Grand Plan desktop UI in the game viewport with a mouse cursor.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"

#include "GrandPlanPlayerController.generated.h"

class SGrandPlanRoot;

UCLASS()
class GRANDPLAN_API AGrandPlanPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TSharedPtr<SGrandPlanRoot> Root;
};
