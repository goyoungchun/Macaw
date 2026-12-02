#pragma once

#include "Core/GuidHash.h"
#include "Engine/WorldPartition/FWorldPartitionTypes.h"

#include <filesystem>

namespace Engine {

	// 빌드된 월드 파티션 메타데이터와 셀 매핑 정보를 보관
	struct FWorldPartitionManifest {
		static constexpr Uint32 CurrentVersion{1u};

		Uint32 mVersion{CurrentVersion};
		Core::FString mSourceScene{};
		Core::FString mBuildId{};
		Uint64 mSourceContentHash{};
		Core::FString mPersistentScenePath{"Persistent.scene"};
		Engine::FWorldPartitionSettings mSettings{};
		Uint32 mSourceActorCount{};
		Uint32 mPersistentActorCount{};
		Uint32 mSpatialActorCount{};
		Core::TArray<Engine::FWorldPartitionCellDesc> mCells{};
		Core::TMap<Core::FGuid, Engine::FCellIndex, Core::FGuidHash> mActorCellMap{};

		// 원본 씬 경로에서 생성 결과 디렉터리와 파일 경로를 유도
		static std::filesystem::path GetGeneratedDirectory(const std::filesystem::path& SourceScenePath);
		static std::filesystem::path GetManifestPath(const std::filesystem::path& SourceScenePath);
		static std::filesystem::path GetPersistentScenePath(const std::filesystem::path& SourceScenePath);
		static Core::FString MakeCellRelativePath(const Engine::FCellIndex& Index);

		// 원본 씬 파일과 파티션 설정의 결합 해시를 계산해 구버전 빌드를 판별
		static Uint64 ComputeSourceSignature(const std::filesystem::path& SourceScenePath, const Engine::FWorldPartitionSettings& Settings);

		bool SaveToFile(const std::filesystem::path& Path, Core::FString& OutError) const;
		bool LoadFromFile(const std::filesystem::path& Path, Core::FString& OutError);
	};

}
