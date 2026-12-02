#include "Engine/WorldPartition/FCellLoadJob.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include "Engine/WorldPartition/FCellSerializer.h"
#include "Serialization/JsonArchive.h"

#include <algorithm>
#include <chrono>
#include <fstream>

namespace Engine {

	FCellLoadJob::FCellLoadJob() = default;

	FCellLoadJob::~FCellLoadJob() {
		Cancel();
	}

	bool FCellLoadJob::Start(const Engine::FCellIndex& CellIndex, const std::filesystem::path& FilePath) {
		Cancel();

		if (FilePath.empty()) {
			Fail("Cell file path is empty");

			return false;
		}

		mCellIndex = CellIndex;
		mFilePath = FilePath;
		mArchive = std::make_unique<Serialization::FJsonArchive>(Core::EArchiveMode::Loading);
		mLevel.reset();
		mLoadState = {};
		mParseFinished.store(false, std::memory_order_release);
		mParseSucceeded = false;
		mParseError.clear();
		mError.clear();
		mProgress = 0.05f;
		mState = Engine::ECellLoadJobState::ParsingAsync;

		// 워커 스레드는 파일 읽기와 JSON 파싱만 수행하고 엔진 객체는 건드리지 않음
		mParseThread = std::jthread{[this](std::stop_token StopToken) {
			std::ifstream File{mFilePath, std::ios::binary};

			if (!File.is_open()) {
				mParseError = "Cannot open cell file";
				mParseSucceeded = false;
				mParseFinished.store(true, std::memory_order_release);

				return;
			}

			const Core::FString Content{std::istreambuf_iterator<char>{File}, std::istreambuf_iterator<char>{}};

			if (StopToken.stop_requested()) {
				mParseSucceeded = false;
				mParseFinished.store(true, std::memory_order_release);

				return;
			}

			if (mArchive == nullptr || !mArchive->Parse(Content)) {
				mParseError = mArchive != nullptr ? mArchive->GetError() : "Cell archive is invalid";
				mParseSucceeded = false;
				mParseFinished.store(true, std::memory_order_release);

				return;
			}

			mParseSucceeded = true;
			mParseFinished.store(true, std::memory_order_release);
		}};

		return true;
	}

	void FCellLoadJob::Step(Engine::UWorld* TargetWorld, double& InOutRemainingBudgetMs) {
		if (!IsActive()) {
			return;
		}

		const std::chrono::steady_clock::time_point StartTime{std::chrono::steady_clock::now()};
		bool PerformedWork{};

		while (IsActive()) {
			if (mState == Engine::ECellLoadJobState::ParsingAsync) {
				if (!mParseFinished.load(std::memory_order_acquire)) {
					break;
				}

				JoinWorker();

				if (!mParseSucceeded) {
					Fail(mParseError.empty() ? "Cell file parsing failed" : mParseError);

					break;
				}

				Engine::FCellIndex ParsedIndex{};

				if (!Engine::FCellSerializer::BeginCellLoad(*mArchive, ParsedIndex, mLoadState)) {
					Fail(mArchive->HasError() ? mArchive->GetError() : "Invalid cell file header");

					break;
				}

				mProgress = 0.25f;
				mState = Engine::ECellLoadJobState::DeserializingActors;
				PerformedWork = true;
			} else if (mState == Engine::ECellLoadJobState::DeserializingActors) {
				if (mLoadState.mDeserializedActors < mLoadState.mTotalActors) {
					Core::FString Label{};

					if (!Engine::FCellSerializer::StepDeserializeActor(*mArchive, mLoadState, Label)) {
						Fail(mArchive->HasError() ? mArchive->GetError() : "Failed to deserialize cell actor");

						break;
					}

					const float Ratio{mLoadState.mTotalActors > 0u ? static_cast<float>(mLoadState.mDeserializedActors) / static_cast<float>(mLoadState.mTotalActors) : 1.0f};
					mProgress = 0.25f + Ratio * 0.45f;
					PerformedWork = true;
				} else {
					mState = Engine::ECellLoadJobState::FinalizingReferences;
				}
			} else if (mState == Engine::ECellLoadJobState::FinalizingReferences) {
				if (!Engine::FCellSerializer::FinalizeCellReferences(*mArchive, TargetWorld, mLoadState)) {
					Fail(mArchive->HasError() ? mArchive->GetError() : "Failed to bind cell references");

					break;
				}

				mLevel = CoreUObject::NewObject<Engine::ULevel>();

				if (mLevel == nullptr) {
					Fail("Cannot create streaming level for cell");

					break;
				}

				mLevel->SetName("Cell_" + std::to_string(mCellIndex.X) + "_" + std::to_string(mCellIndex.Y));
				mProgress = 0.75f;
				mState = Engine::ECellLoadJobState::AddingActors;
				PerformedWork = true;
			} else if (mState == Engine::ECellLoadJobState::AddingActors) {
				if (mLoadState.mRegisteredActors < mLoadState.mPendingActors.size()) {
					Core::FString Label{};

					if (!Engine::FCellSerializer::StepAddActorToLevel(*mArchive, mLevel.get(), mLoadState, Label)) {
						Fail(mArchive->HasError() ? mArchive->GetError() : "Failed to attach actor to streaming level");

						break;
					}

					const float Ratio{!mLoadState.mPendingActors.empty() ? static_cast<float>(mLoadState.mRegisteredActors) / static_cast<float>(mLoadState.mPendingActors.size()) : 1.0f};
					mProgress = 0.75f + Ratio * 0.25f;
					PerformedWork = true;
				} else {
					mArchive.reset();
					mLoadState = {};
					mProgress = 1.0f;
					mState = Engine::ECellLoadJobState::Ready;
					break;
				}
			} else {
				break;
			}

			const double ElapsedMs{std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - StartTime).count()};

			if (PerformedWork && ElapsedMs >= InOutRemainingBudgetMs) {
				break;
			}
		}

		const double TotalElapsedMs{std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - StartTime).count()};
		InOutRemainingBudgetMs = std::max(0.0, InOutRemainingBudgetMs - TotalElapsedMs);
	}

	void FCellLoadJob::Cancel() {
		if (mParseThread.joinable()) {
			mParseThread.request_stop();
			mParseThread.join();
		}

		mArchive.reset();
		mLevel.reset();
		mLoadState = {};
		mParseFinished.store(false, std::memory_order_release);
		mParseSucceeded = false;
		mParseError.clear();
		mError.clear();
		mProgress = 0.0f;
		mState = Engine::ECellLoadJobState::Idle;
	}

	Engine::ECellLoadJobState FCellLoadJob::GetState() const {
		return mState;
	}

	const Engine::FCellIndex& FCellLoadJob::GetCellIndex() const {
		return mCellIndex;
	}

	bool FCellLoadJob::IsActive() const {
		return mState == Engine::ECellLoadJobState::ParsingAsync || mState == Engine::ECellLoadJobState::DeserializingActors || mState == Engine::ECellLoadJobState::FinalizingReferences || mState == Engine::ECellLoadJobState::AddingActors;
	}

	bool FCellLoadJob::IsReady() const {
		return mState == Engine::ECellLoadJobState::Ready;
	}

	bool FCellLoadJob::HasFailed() const {
		return mState == Engine::ECellLoadJobState::Failed;
	}

	float FCellLoadJob::GetProgress() const {
		return mProgress;
	}

	const Core::FString& FCellLoadJob::GetError() const {
		return mError;
	}

	std::unique_ptr<Engine::ULevel> FCellLoadJob::TakeLevel() {
		if (mState != Engine::ECellLoadJobState::Ready) {
			return nullptr;
		}

		mState = Engine::ECellLoadJobState::Idle;

		return std::move(mLevel);
	}

	void FCellLoadJob::JoinWorker() {
		if (mParseThread.joinable()) {
			mParseThread.join();
		}
	}

	void FCellLoadJob::Fail(const Core::FString& Message) {
		JoinWorker();
		mArchive.reset();
		mLevel.reset();
		mLoadState = {};
		mError = Message;
		mState = Engine::ECellLoadJobState::Failed;
	}

}
