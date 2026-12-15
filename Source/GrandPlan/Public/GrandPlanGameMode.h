// The game has no 3D world: the game mode only sets up a player controller that shows the UI.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "GrandPlanGameMode.generated.h"

UCLASS()
class GRANDPLAN_API AGrandPlanGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGrandPlanGameMode();
};
