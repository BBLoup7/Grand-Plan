#include "GrandPlanGameMode.h"

#include "GrandPlanPlayerController.h"

AGrandPlanGameMode::AGrandPlanGameMode()
{
	PlayerControllerClass = AGrandPlanPlayerController::StaticClass();
}
