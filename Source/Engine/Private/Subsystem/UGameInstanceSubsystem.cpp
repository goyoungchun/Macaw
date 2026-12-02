#include "Engine/Subsystem/UGameInstanceSubsystem.h"
#include "Engine/UGameInstance.h"
#include "CoreUObject/Reflection/Cast.h"

namespace Engine {

	Engine::UGameInstance* UGameInstanceSubsystem::GetGameInstance() const {
		return CoreUObject::Cast<Engine::UGameInstance>(GetOuter());
	}

	void UGameInstanceSubsystem::OnWorldChanged(Engine::UWorld* PreviousWorld, Engine::UWorld* NextWorld) {
		(void)PreviousWorld;
		(void)NextWorld;
	}

	void UGameInstanceSubsystem::Tick(float DeltaTime) {
		(void)DeltaTime;
	}

}
