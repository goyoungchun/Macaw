#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "Engine/Subsystem/UWorldSubsystem.h"
#include "Engine/WorldPartition/FCellLoadJob.h"
#include "Engine/WorldPartition/FWorldPartitionGrid.h"
#include "Engine/WorldPartition/FWorldPartitionManifest.h"
#include "Engine/WorldPartition/FWorldPartitionTypes.h"

#include <filesystem>
#include <memory>

#include "UWorldPartitionSubsystem.generated.h"

namespace Engine {

	class ULevel;

	// 런타임 셀의 로드·활성화·제거 상태 머신과 스트리밍 작업을 관리하는 월드 서브시스템
	UCLASS()
	class UWorldPartitionSubsystem final : public Engine::UWorldSubsystem {
		GENERATED_BODY()

	public:
		// 런타임에 각 셀의 현재 상태와 로딩 작업을 추적하는 레코드
		struct FRuntimeCell {
			Engine::FWorldPartitionCellDesc mDesc{};
			Engine::EWorldPartitionCellState mState{Engine::EWorldPartitionCellState::Unloaded};
			Engine::EWorldPartitionCellState mDesiredState{Engine::EWorldPartitionCellState::Unloaded};
			Engine::ULevel* mLoadedLevel{};
			std::unique_ptr<Engine::ULevel> mStagedLevel{};
			std::unique_ptr<Engine::FCellLoadJob> mLoadJob{};
			float mLastDistanceSquared{};
			float mLoadProgress{};
			Core::FString mError{};
			bool mForcedLoaded{};
			bool mForcedUnloaded{};
		};

		// 디버그 패널과 성능 확인에 사용하는 런타임 스트리밍 통계
		struct FRuntimeStats {
			Uint32 mTotalCells{};
			Uint32 mUnloadedCells{};
			Uint32 mLoadingCells{};
			Uint32 mLoadedCells{};
			Uint32 mActivatingCells{};
			Uint32 mActivatedCells{};
			Uint32 mDeactivatingCells{};
			Uint32 mUnloadingCells{};
			Uint32 mFailedCells{};
			Uint32 mActiveActors{};
			Uint32 mPendingJobs{};
			float mLastStreamingTimeMs{};
		};

	public:
		UWorldPartitionSubsystem();
		~UWorldPartitionSubsystem() override;

	public:
		void Initialize() override;
		void Deinitialize() override;
		void Tick(float DeltaTime) override;

		// 빌드된 Manifest 파일로 런타임 격자와 셀 메타데이터를 초기화
		bool InitializeFromManifest(const std::filesystem::path& ManifestPath, Core::FString& OutError);

		// 시작 위치나 텔레포트 목적지 주변의 필수 셀을 먼저 활성화해 충돌체를 확보
		bool LoadInitialCellsAtPosition(const FVector& Position, Core::FString& OutError);

		// 목적지 위치 주변 셀을 동기 준비해 텔레포트 직후 낙하를 방지
		bool PrepareLocationForTeleport(const FVector& TargetLocation, Core::FString& OutError);

		// 지정 위치의 활성화 반경 내 셀 중 현재 활성화된 개수를 조회
		bool QueryActivationProgressAtPosition(const FVector& TargetLocation, Uint32& OutActivatedCount, Uint32& OutRequiredCount) const;

		// 매 프레임 스트리밍 소스 기준 셀 로드·활성화·비활성화·언로드를 갱신
		void UpdateStreaming(float DeltaTime);

		bool IsPartitionActive() const;
		bool IsStreamingPaused() const;
		void SetStreamingPaused(bool Paused);

		void AddStreamingSource(const Engine::FStreamingSource& Source);
		void RemoveStreamingSource(const Core::FString& Name);

		bool ForceLoadCell(const Engine::FCellIndex& Index);
		bool ForceUnloadCell(const Engine::FCellIndex& Index, bool AllowPlayerCell = false);
		void ClearCellOverrides(const Engine::FCellIndex& Index);

		Engine::UWorldPartitionSubsystem::FRuntimeStats GetRuntimeStats() const;
		const Engine::FWorldPartitionManifest& GetManifest() const;
		const Engine::FWorldPartitionGrid& GetGrid() const;
		const Core::TMap<Engine::FCellIndex, Engine::UWorldPartitionSubsystem::FRuntimeCell, Engine::FCellIndexHash>& GetRuntimeCells() const;
		const Core::TArray<Engine::FStreamingSource>& GetStreamingSources() const;

	private:
		void UpdateStreamingSources();
		void CalculateDesiredCellStates();
		void PropagateCellDependencies();
		void RequestCellLoads();
		void ProcessStreamingJobs(float TotalBudgetMs);
		void RequestCellActivations();
		void RequestCellDeactivationsAndUnloads();
		void RebindWorldObjectReferences();
		void PruneUnusedWorldAssets();
		bool ActivateStagedCell(Engine::UWorldPartitionSubsystem::FRuntimeCell& Cell);
		void UnloadCellImmediate(Engine::UWorldPartitionSubsystem::FRuntimeCell& Cell);

	private:
		bool mPartitionActive{};
		bool mStreamingPaused{};
		std::filesystem::path mGeneratedDir{};
		Engine::FWorldPartitionManifest mManifest{};
		Engine::FWorldPartitionSettings mSettings{};
		Engine::FWorldPartitionGrid mGrid{};
		Core::TMap<Engine::FCellIndex, Engine::UWorldPartitionSubsystem::FRuntimeCell, Engine::FCellIndexHash> mRuntimeCells{};
		Core::TArray<Engine::FStreamingSource> mStreamingSources{};
		FVector mPreviousPlayerPosition{};
		FVector mPlayerForwardXY{};
		bool mHasPreviousPlayerPosition{};
		float mLastStreamingTimeMs{};
	};

}
