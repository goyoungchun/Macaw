#pragma once

#include "Engine/EWorldType.h"
#include "Engine/FWorldSerializer.h"
#include "Engine/WorldPartition/FWorldPartitionTypes.h"

#include <filesystem>
#include <memory>

namespace Asset {
	class FAssetManager;
}

namespace Core {
	class FArchive;
}

namespace Engine {

	class AActor;
	class FWorldContext;
	class ULevel;
	class UWorld;

	// 개별 셀과 영속 씬 파일의 직렬화 및 점진적 역직렬화를 담당
	class FCellSerializer {
	public:
		static constexpr Uint32 CurrentVersion{1u};

		// 셀에 속한 액터 목록을 독립 셀 파일로 저장
		static bool SaveCell(const std::filesystem::path& FilePath, const Engine::FCellIndex& CellIndex, const Core::TArray<Engine::AActor*>& Actors, Core::FString& OutError);

		// 셀 파일을 동기 방식으로 읽어 미등록 스트리밍 레벨로 구성
		static bool LoadCellSync(const std::filesystem::path& FilePath, Engine::UWorld* TargetWorld, std::unique_ptr<Engine::ULevel>& OutLevel, Core::FString& OutError);

		// 점진적 셀 로드의 헤더 검증 및 액터 배열 진입
		static bool BeginCellLoad(Core::FArchive& Archive, Engine::FCellIndex& OutCellIndex, Engine::FWorldIncrementalLoadState& State);

		// 셀 파일에서 다음 액터 하나를 역직렬화
		static bool StepDeserializeActor(Core::FArchive& Archive, Engine::FWorldIncrementalLoadState& State, Core::FString& OutActorLabel);

		// 월드 전체 객체 맵과 결합해 셀 내부 및 크로스 레벨 참조를 복원
		static bool FinalizeCellReferences(Core::FArchive& Archive, const Engine::UWorld* World, Engine::FWorldIncrementalLoadState& State);

		// 역직렬화된 다음 액터 하나를 대상 스트리밍 레벨에 추가
		static bool StepAddActorToLevel(Core::FArchive& Archive, Engine::ULevel* TargetLevel, Engine::FWorldIncrementalLoadState& State, Core::FString& OutActorLabel);

		// 원본 월드를 건드리지 않고 영속 액터만 담은 런타임 Persistent.scene을 저장
		static bool SavePersistentScene(const std::filesystem::path& FilePath, const Engine::FWorldContext* SourceContext, const Core::TArray<Engine::AActor*>& PersistentActors, Core::FString& OutError);

		// 런타임 Persistent.scene을 읽어 새 월드 컨텍스트를 생성
		static std::unique_ptr<Engine::FWorldContext> LoadPersistentScene(const std::filesystem::path& FilePath, Asset::FAssetManager* Assets, Engine::EWorldType Type, Core::FString& OutError);

		// 원본 씬에 유효한 월드 파티션 빌드가 있으면 Persistent.scene과 Manifest로 런타임 컨텍스트를 초기화
		static bool TryLoadPartitionedScene(const std::filesystem::path& SourceScenePath, Asset::FAssetManager* Assets, Engine::EWorldType Type, bool EnforceFreshness, std::unique_ptr<Engine::FWorldContext>& OutContext, bool& OutHandledPartition, Core::FString& OutError);
	};

}
