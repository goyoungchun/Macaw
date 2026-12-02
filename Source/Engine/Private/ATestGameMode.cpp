#include "Engine/ATestGameMode.h"

namespace Engine {

	ATestGameMode::ATestGameMode() {
		SetDefaultPawnClassName("ATestCharacter");
		SetPlayerControllerClassName("APlayerController");
		SetHUDClassName("AGameHUD");
		SetRespectGameInstancePawnSelection(true);
	}

	ATestGameMode::~ATestGameMode() = default;

}
