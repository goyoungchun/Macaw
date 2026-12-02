#pragma once

#include "Core/ReflectionMacros.h"
#include "Engine/AGameMode.h"
#include "ATestGameMode.generated.h"

namespace Engine {

	// 테스트 캐릭터, 기본 플레이어 컨트롤러, 기본 게임 HUD를 사용하는 테스트용 게임 모드
	UCLASS()
	class ATestGameMode final : public Engine::AGameMode {
		GENERATED_BODY()

	public:
		ATestGameMode();
		~ATestGameMode() override;
	};

}
