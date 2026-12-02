#pragma once

#include "Core/Types.h"
#include "Engine/WorldPartition/FWorldPartitionGrid.h"
#include "Engine/WorldPartition/FWorldPartitionManifest.h"
#include "Engine/WorldPartition/FWorldPartitionTypes.h"

#include <filesystem>
#include <chrono>

namespace Engine {
	class AActor;
	class FWorldContext;
	class UWorld;
}

namespace Editor {

	class FEditorContext;

	// 월드 파티션 빌드 실행 결과와 통계를 담는 보고서
	struct FWorldPartitionBuildReport {
		bool mSucceeded{};
		Uint32 mSourceActorCount{};
		Uint32 mPersistentActorCount{};
		Uint32 mSpatialActorCount{};
		Uint32 mGeneratedCellCount{};
		Uint64 mGeneratedFileBytes{};
		double mBuildTimeSeconds{};
		Core::FString mBuildId{};
		Core::FString mOutputDirectory{};
		Core::TArray<Core::FString> mWarnings{};
		Core::FString mError{};
	};

	// 에디터 월드를 변경하지 않고 공간 분할과 런타임 파티션 파일을 생성하는 빌더
	class FWorldPartitionBuilder {
	public:
		// 게임플레이 필수 액터, 동적 액터, 전역 환경 액터의 영속 소속 강제 여부를 판정
		static bool ShouldForcePersistent(const Engine::AActor& Actor, float CellSize);

		// 원본 에디터 월드의 액터를 읽기 전용으로 분석해 디스크립터와 격자를 구성
		static bool AnalyzeActors(const Engine::UWorld& EditorWorld, const Engine::FWorldPartitionSettings& Settings, Core::TArray<Engine::FWorldPartitionActorDesc>& OutDescriptors, Engine::FWorldPartitionGrid& OutGrid, Core::TArray<Core::FString>& OutWarnings);

		// 현재 씬과 디스크 Manifest 해시를 비교해 최신 빌드 상태를 판별
		static Engine::EWorldPartitionBuildStatus EvaluateBuildStatus(const Editor::FEditorContext& Context, Engine::FWorldPartitionManifest* OutManifest = nullptr);

		// 임시 디렉터리에서 영속 씬, 셀 파일, Manifest를 생성·검증한 뒤 안전하게 교체
		static bool BuildPartition(const Engine::FWorldContext& EditorContext, const std::filesystem::path& SourceScenePath, const Engine::FWorldPartitionSettings& Settings, Editor::FWorldPartitionBuildReport& OutReport);
	};

	// 두 편집 패널이 빌드 상태와 격자 분석 결과를 공유합니다.
	class FWorldPartitionEditorCache {
	public:
		struct FBuildSnapshot {
			Engine::EWorldPartitionBuildStatus mStatus{};
			Engine::FWorldPartitionManifest mManifest{};
		};

		struct FGridSnapshot {
			Core::TArray<Engine::FWorldPartitionActorDesc> mDescriptors{};
			Engine::FWorldPartitionGrid mGrid{};
			Core::TArray<Core::FString> mWarnings{};
		};

		const FBuildSnapshot& GetBuildSnapshot(const FEditorContext& Context);
		const FGridSnapshot& GetGridSnapshot(const FEditorContext& Context);
		void InvalidateBuildStatus();

	private:
		void RefreshFileStamp(const std::filesystem::path& ScenePath);

		FBuildSnapshot mBuild{};
		FGridSnapshot mGrid{};
		const Engine::UWorld* mBuildWorld{};
		const Engine::UWorld* mGridWorld{};
		std::filesystem::path mBuildPath{};
		Uint64 mBuildRevision{};
		Uint64 mGridRevision{};
		Engine::FWorldPartitionSettings mBuildSettings{};
		Engine::FWorldPartitionSettings mGridSettings{};
		bool mBuildValid{};
		bool mGridValid{};
		bool mBuildUnsavedEdits{};
		std::chrono::steady_clock::time_point mLastFileCheck{};
		std::filesystem::file_time_type mSceneWriteTime{};
		std::filesystem::file_time_type mManifestWriteTime{};
		std::filesystem::file_time_type mGeneratedWriteTime{};
		std::filesystem::file_time_type mCellsWriteTime{};
	};

}
