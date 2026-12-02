/**
 * @file FWorldSerializer.h
 * @brief 월드 액터와 컴포넌트의 직렬화 및 객체 참조 복원에 대한 선언입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"
#include "Core/Guid.h"
#include "Core/GuidHash.h"
#include "Core/ReflectionMacros.h"

#include <memory>
#include <utility>

namespace Core {
    class FArchive;
}

namespace CoreUObject {
	class UObject;
}

namespace Engine {

    class FWorldContext;
    class AActor;
	class ULevel;
	class USceneComponent;
	class UWorld;

	// 프레임 분할 점진적 월드 로드가 유지하는 중간 직렬화 상태
	struct FWorldIncrementalLoadState {
		FWorldIncrementalLoadState();
		~FWorldIncrementalLoadState();
		FWorldIncrementalLoadState(Engine::FWorldIncrementalLoadState&&) noexcept;
		Engine::FWorldIncrementalLoadState& operator=(Engine::FWorldIncrementalLoadState&&) noexcept;

		Core::TMap<Core::FGuid, CoreUObject::UObject*, Core::FGuidHash> mObjects{};
		Core::TArray<std::pair<Engine::USceneComponent*, Core::FGuid>> mAttachments{};
		Core::TArray<std::unique_ptr<Engine::AActor>> mPendingActors{};
		Uint32 mTotalActors{};
		Uint32 mDeserializedActors{};
		Uint32 mRegisteredActors{};
		bool mActorsArrayOpen{};
		bool mLevelObjectOpen{};
		bool mWorldObjectOpen{};
		bool mReferencesBound{};
	};

    /**
     * @brief 월드 액터와 컴포넌트의 직렬화 및 객체 참조 복원을 담당합니다.
     */
    class FWorldSerializer {
    public:
        /**
         * @brief 월드의 액터·컴포넌트와 활성 카메라·입력 대상 참조를 직렬화합니다.
         * @param[in,out] Archive 모드에 따라 값을 읽거나 쓸 아카이브입니다.
         * @param[in] Context 직렬화할 월드 컨텍스트입니다.
         */
        static void Serialize(Core::FArchive& Archive, const Engine::FWorldContext* Context);

		// 원본 월드를 수정하지 않고 지정한 영속 액터 목록만 씬 형식으로 저장
		static void SerializeFilteredWorld(Core::FArchive& Archive, const Engine::FWorldContext* Context, const Core::TArray<Engine::AActor*>& Actors);

        /**
         * @brief 액터 목록과 소유 컴포넌트 및 객체 식별자를 아카이브에 저장합니다.
         * @param[in,out] Archive 모드에 따라 값을 읽거나 쓸 아카이브입니다.
         * @param[in] Actors 직렬화하거나 수집할 액터 목록입니다.
         */
        static void SaveActors(Core::FArchive& Archive, const Core::TArray<Engine::AActor*>& Actors);

        /**
         * @brief 아카이브에서 액터와 컴포넌트를 생성하고 내부 객체 참조를 복원합니다.
         * @param[in,out] Archive 모드에 따라 값을 읽거나 쓸 아카이브입니다.
         * @return 로드한 액터들의 단독 소유 목록이며 오류는 아카이브에서 조회합니다.
         */
        static Core::TArray<std::unique_ptr<Engine::AActor>> LoadActors(Core::FArchive& Archive);

		// 점진적 월드 로드를 시작하고 전체 액터 수를 확보
		static bool BeginIncrementalLoad(Core::FArchive& Archive, const Engine::FWorldContext* Context, Engine::FWorldIncrementalLoadState& State);

		// 셀 아카이브의 액터 배열 점진적 로드를 시작
		static bool BeginActorsIncrementalLoad(Core::FArchive& Archive, Engine::FWorldIncrementalLoadState& State);

		// 다음 액터 하나의 직렬화 데이터를 역직렬화
		static bool StepDeserializeActor(Core::FArchive& Archive, Engine::FWorldIncrementalLoadState& State, Core::FString& OutActorLabel);

		// 역직렬화된 모든 액터의 계층 부착과 객체 참조 바인딩 마무리
		static bool FinalizeDeserializedActors(Core::FArchive& Archive, Engine::FWorldIncrementalLoadState& State);

		// 기존 월드의 객체 맵을 합쳐 크로스 레벨 객체 참조와 부착 관계를 복원
		static bool FinalizeActorsWithWorldContext(Core::FArchive& Archive, const Engine::UWorld* World, Engine::FWorldIncrementalLoadState& State);

		// 다음 액터 하나를 영속 레벨에 등록하며 관련 에셋을 로드
		static bool StepRegisterActor(Core::FArchive& Archive, const Engine::FWorldContext* Context, Engine::FWorldIncrementalLoadState& State, Core::FString& OutActorLabel);

		// 다음 액터 하나를 지정한 대상 레벨에 등록
		static bool StepRegisterActorToLevel(Core::FArchive& Archive, Engine::ULevel* TargetLevel, Engine::FWorldIncrementalLoadState& State, Core::FString& OutActorLabel);

		// 월드 참조와 월드 설정을 복원하고 컨테이너 닫기
		static bool EndIncrementalLoad(Core::FArchive& Archive, const Engine::FWorldContext* Context, Engine::FWorldIncrementalLoadState& State);
    };

}
