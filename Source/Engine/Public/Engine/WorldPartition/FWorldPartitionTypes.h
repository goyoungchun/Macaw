#pragma once

#include "Core/Guid.h"
#include "Core/Math/FBox.h"
#include "Core/Math/FTransform.h"
#include "Core/Math/FVector.h"
#include "Core/Types.h"

#include <cstddef>

namespace Engine {

	// 평면 균일 격자의 셀 정수 좌표
	struct FCellIndex {
		Int32 X{};
		Int32 Y{};

		bool operator==(const Engine::FCellIndex& Other) const = default;
	};

	// 셀 좌표에 대한 공간 해시 함수
	struct FCellIndexHash {
		std::size_t operator()(const Engine::FCellIndex& Key) const noexcept {
			return static_cast<std::size_t>((static_cast<Uint32>(Key.X) * 73856093u) ^ (static_cast<Uint32>(Key.Y) * 19349663u));
		}
	};

	// 월드 파티션 빌드 상태
	enum class EWorldPartitionBuildStatus : Uint8 {
		Disabled,
		NotBuilt,
		Dirty,
		Building,
		Ready,
		Failed
	};

	// 런타임 셀의 스트리밍 상태 머신 단계
	enum class EWorldPartitionCellState : Uint8 {
		Unloaded,
		Loading,
		Loaded,
		Activating,
		Activated,
		Deactivating,
		Unloading,
		Failed
	};

	// 월드 설정에 저장되는 파티션 격자 및 스트리밍 매개변수
	struct FWorldPartitionSettings {
		bool mEnabled{};
		FVector mGridOrigin{};
		float mCellSize{128.0f};
		float mActivationRange{256.0f};
		float mLoadRange{384.0f};
		float mUnloadRange{512.0f};
		float mStreamingBudgetMs{3.0f};
		Int32 mMaxConcurrentLoadJobs{4};

		bool operator==(const Engine::FWorldPartitionSettings& Other) const = default;
	};

	// 에디터 액터의 빌드 시점 공간 분류 메타데이터
	struct FWorldPartitionActorDesc {
		Core::FGuid mActorGuid{};
		Core::FString mActorName{};
		Core::FString mClassName{};
		FTransform mTransform{};
		FBox mBounds{};
		bool mHasValidBounds{};
		bool mIsSpatiallyLoaded{true};
		Engine::FCellIndex mOwnerCell{};
		Core::TArray<Core::FGuid> mReferencedActors{};
	};

	// 런타임에 로드 전에도 유지되는 셀 메타데이터
	struct FWorldPartitionCellDesc {
		Engine::FCellIndex mIndex{};
		FBox mBounds{};
		Core::FString mFilePath{};
		Uint32 mActorCount{};
		Core::TArray<Core::FGuid> mActorGuids{};
		Core::TArray<Engine::FCellIndex> mDependencies{};
	};

	// 스트리밍 범위 평가에 사용되는 기준 위치와 반경 정보
	struct FStreamingSource {
		Core::FString mName{};
		FVector mPosition{};
		float mActivationRange{256.0f};
		float mLoadRange{384.0f};
		float mUnloadRange{512.0f};
		Int32 mPriority{};
		bool mEnabled{true};
	};

}
