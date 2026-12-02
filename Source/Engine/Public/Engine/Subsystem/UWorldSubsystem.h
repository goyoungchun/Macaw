/**
 * @file
 * @brief 월드 인스턴스의 생명 주기를 따르는 서브시스템 기반 타입을 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/Subsystem/USubsystem.h"
#include "UWorldSubsystem.generated.h"

namespace Engine {

    class UWorld;

    /** @brief 각 월드가 생성하고 소유하는 독립 서브시스템의 공통 기반 객체입니다. */
    UCLASS(Abstract)
    class UWorldSubsystem : public Engine::USubsystem {
        GENERATED_BODY()

    public:
        /**
         * @brief Outer를 이 서브시스템이 속한 월드로 해석합니다.
         * @return 월드의 비소유 주소입니다. Outer가 월드가 아니면 nullptr입니다.
         */
        Engine::UWorld* GetWorld() const;

		// 월드의 BeginPlay 직후 서브시스템별 런타임 복원 훅
		virtual void OnWorldBeginPlay() {}

		// 실행 중인 월드의 안전한 프레임 경계에서 호출되는 서브시스템 갱신 훅
		virtual void Tick(float) {}
    };

}
