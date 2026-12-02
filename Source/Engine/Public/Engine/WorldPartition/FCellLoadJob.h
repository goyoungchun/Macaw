#pragma once

#include "Core/Types.h"
#include "Engine/FWorldSerializer.h"
#include "Engine/WorldPartition/FWorldPartitionTypes.h"

#include <atomic>
#include <filesystem>
#include <memory>
#include <thread>

namespace Serialization {
	class FJsonArchive;
}

namespace Engine {

	class ULevel;
	class UWorld;

	// 비동기 셀 로딩 작업의 진행 단계
	enum class ECellLoadJobState : Uint8 {
		Idle,
		ParsingAsync,
		DeserializingActors,
		FinalizingReferences,
		AddingActors,
		Ready,
		Failed
	};

	// 워커 스레드 파일 파싱과 메인 스레드 분할 역직렬화로 셀 스트리밍 레벨을 준비
	class FCellLoadJob {
	public:
		FCellLoadJob();
		~FCellLoadJob();

		FCellLoadJob(const Engine::FCellLoadJob&) = delete;
		Engine::FCellLoadJob& operator=(const Engine::FCellLoadJob&) = delete;

	public:
		bool Start(const Engine::FCellIndex& CellIndex, const std::filesystem::path& FilePath);

		// 공유 프레임 예산 내에서 역직렬화 및 레벨 조립을 점진적으로 수행
		void Step(Engine::UWorld* TargetWorld, double& InOutRemainingBudgetMs);

		void Cancel();

		Engine::ECellLoadJobState GetState() const;
		const Engine::FCellIndex& GetCellIndex() const;
		bool IsActive() const;
		bool IsReady() const;
		bool HasFailed() const;
		float GetProgress() const;
		const Core::FString& GetError() const;

		// 조립이 끝난 미등록 스트리밍 레벨의 소유권을 반환
		std::unique_ptr<Engine::ULevel> TakeLevel();

	private:
		void JoinWorker();
		void Fail(const Core::FString& Message);

	private:
		Engine::FCellIndex mCellIndex{};
		std::filesystem::path mFilePath{};
		std::unique_ptr<Serialization::FJsonArchive> mArchive{};
		std::unique_ptr<Engine::ULevel> mLevel{};
		Engine::FWorldIncrementalLoadState mLoadState{};

		std::jthread mParseThread{};
		std::atomic<bool> mParseFinished{};
		bool mParseSucceeded{};
		Core::FString mParseError{};

		Engine::ECellLoadJobState mState{Engine::ECellLoadJobState::Idle};
		float mProgress{};
		Core::FString mError{};
	};

}
