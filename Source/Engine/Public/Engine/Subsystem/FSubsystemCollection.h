/**
 * @file
 * @brief 생명 주기 범위에 맞는 서브시스템을 생성하고 소유하는 컬렉션을 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/Subsystem/USubsystem.h"

#include <concepts>
#include <memory>

namespace Engine {

	class UWorld;

    /** @brief 리플렉션으로 서브시스템 인스턴스를 생성하고 초기화 및 해제 순서를 관리합니다. */
    class FSubsystemCollection final {
    public:
        /** @brief 아직 초기화하지 않은 빈 컬렉션을 생성합니다. */
        FSubsystemCollection() = default;
        /** @brief 남아 있는 서브시스템의 종료 콜백을 호출하고 인스턴스를 해제합니다. */
        ~FSubsystemCollection();

        FSubsystemCollection(const FSubsystemCollection&) = delete; ///< 서브시스템 인스턴스의 단독 소유권을 보호하기 위해 복사 생성을 금지합니다.
        FSubsystemCollection& operator=(const FSubsystemCollection&) = delete; ///< 서브시스템 인스턴스의 단독 소유권을 보호하기 위해 복사 대입을 금지합니다.

    public:
        /**
         * @brief 생성 가능한 파생 서브시스템을 모두 만든 뒤 초기화 콜백을 호출합니다.
         * @param[in] Owner 모든 인스턴스의 Outer로 지정할 객체입니다.
         * @param[in] BaseClass 검색 범위를 결정하는 리플렉션 기반 클래스입니다.
         */
        void Initialize(CoreUObject::UObject& Owner, const CoreUObject::UClass* BaseClass);
        /** @brief 초기화의 역순으로 종료 콜백을 호출하고 서브시스템을 파괴합니다. */
        void Deinitialize();

		// 등록된 월드 서브시스템에 BeginPlay 통지 전달
		void NotifyWorldBeginPlay();

		// 등록된 게임 인스턴스 서브시스템에 월드 교체 통지 전달
		void NotifyWorldChanged(Engine::UWorld* PreviousWorld, Engine::UWorld* NextWorld);

		// 등록된 게임 인스턴스 서브시스템 프레임 갱신 호출
		void TickGameInstanceSubsystems(float DeltaTime);

		// 등록된 월드 서브시스템 프레임 갱신 호출
		void TickWorldSubsystems(float DeltaTime);

        /**
         * @brief 요청한 정확한 리플렉션 타입의 서브시스템을 조회합니다.
         * @tparam T 조회할 구체 서브시스템 타입입니다.
         * @return 컬렉션이 소유하는 인스턴스의 비소유 주소입니다. 생성되지 않았으면 nullptr입니다.
         */
        template <typename T>
            requires std::derived_from<T, Engine::USubsystem>
        T* Get() const;

    private:
        /**
         * @brief 리플렉션 클래스가 정확히 같은 서브시스템 인스턴스를 찾습니다.
         * @param[in] Class 조회할 리플렉션 클래스입니다.
         * @return 일치하는 인스턴스의 비소유 주소입니다. 없으면 nullptr입니다.
         */
        Engine::USubsystem* Find(const CoreUObject::UClass* Class) const;

    private:
        Core::TArray<std::unique_ptr<Engine::USubsystem>> mSubsystems{}; ///< 서브시스템 인스턴스의 단독 소유권을 모아 둡니다.
        bool mInitialized{}; ///< 초기화가 시작되었으며 컬렉션을 다시 초기화할 필요가 없는 상태입니다.
        bool mDeinitializing{}; ///< 종료 콜백 중 초기화 또는 중복 해제를 방지합니다.
    };

    template <typename T>
        requires std::derived_from<T, Engine::USubsystem>
    T* FSubsystemCollection::Get() const {
        static_assert(std::same_as<typename T::ReflectionOwner, T>);

        return static_cast<T*>(Find(T::StaticClass()));
    }

}
