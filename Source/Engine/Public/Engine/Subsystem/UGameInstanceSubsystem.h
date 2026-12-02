#pragma once

#include "Engine/Subsystem/USubsystem.h"
#include "UGameInstanceSubsystem.generated.h"

namespace Engine {

	class UGameInstance;
	class UWorld;

	// 게임 인스턴스 수명 동안 유지되는 세션 단위 서브시스템 기반 클래스
	UCLASS(Abstract)
	class UGameInstanceSubsystem : public Engine::USubsystem {
		GENERATED_BODY()

	public:
		// 소유 게임 인스턴스 조회
		Engine::UGameInstance* GetGameInstance() const;

		// 현재 월드가 교체되었을 때 호출되는 확장 지점
		virtual void OnWorldChanged(Engine::UWorld* PreviousWorld, Engine::UWorld* NextWorld);

		// 매 프레임 세션 단위 갱신 확장 지점
		virtual void Tick(float DeltaTime);
	};

}
