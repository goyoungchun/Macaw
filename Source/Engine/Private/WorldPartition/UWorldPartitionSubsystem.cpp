#include "Engine/WorldPartition/UWorldPartitionSubsystem.h"
#include "Asset/FAssetManager.h"
#include "Asset/USkeletalMesh.h"
#include "Asset/UStaticMesh.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Engine/AActor.h"
#include "Engine/APawn.h"
#include "Engine/APlayerController.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include "Engine/UWorldSettings.h"
#include "Engine/WorldPartition/FCellSerializer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace Engine {

	namespace {
		DEFINE_LOG_CATEGORY_STATIC(LogWorldPartition, Log, All);

		Int32 StateRank(Engine::EWorldPartitionCellState State) {
			if (State == Engine::EWorldPartitionCellState::Activated) {
				return 2;
			}

			if (State == Engine::EWorldPartitionCellState::Loaded) {
				return 1;
			}

			return 0;
		}
	}

	UWorldPartitionSubsystem::UWorldPartitionSubsystem() = default;

	UWorldPartitionSubsystem::~UWorldPartitionSubsystem() {
		Deinitialize();
	}

	void UWorldPartitionSubsystem::Initialize() {
	}

	void UWorldPartitionSubsystem::Deinitialize() {
		// 종료 시 모든 비동기 셀 로딩 워커 스레드와 스테이징 레벨을 안전하게 정리
		for (auto& Entry : mRuntimeCells) {
			if (Entry.second.mLoadJob != nullptr) {
				Entry.second.mLoadJob->Cancel();
				Entry.second.mLoadJob.reset();
			}

			Entry.second.mStagedLevel.reset();
			Entry.second.mLoadedLevel = nullptr;
			Entry.second.mState = Engine::EWorldPartitionCellState::Unloaded;
		}

		mRuntimeCells.clear();
		mStreamingSources.clear();
		mGrid.Clear();
		mPartitionActive = false;
		mStreamingPaused = false;
		mHasPreviousPlayerPosition = false;
	}

	void UWorldPartitionSubsystem::Tick(float DeltaTime) {
		if (!mPartitionActive || mStreamingPaused) {
			return;
		}

		UpdateStreaming(DeltaTime);
	}

	bool UWorldPartitionSubsystem::InitializeFromManifest(const std::filesystem::path& ManifestPath, Core::FString& OutError) {
		OutError.clear();
		Deinitialize();

		Engine::FWorldPartitionManifest LoadedManifest{};

		if (!LoadedManifest.LoadFromFile(ManifestPath, OutError)) {
			return false;
		}

		mManifest = std::move(LoadedManifest);
		mGeneratedDir = ManifestPath.parent_path();
		mSettings = mManifest.mSettings;

		if (Engine::UWorld* World{GetWorld()}; World != nullptr && World->GetWorldSettings() != nullptr) {
			World->GetWorldSettings()->SetWorldPartitionSettings(mSettings);
		}

		mGrid.Configure(mSettings.mGridOrigin, mSettings.mCellSize);

		for (const Engine::FWorldPartitionCellDesc& Desc : mManifest.mCells) {
			mGrid.RegisterCell(Desc);
			Engine::UWorldPartitionSubsystem::FRuntimeCell Cell{};
			Cell.mDesc = Desc;
			Cell.mState = Engine::EWorldPartitionCellState::Unloaded;
			Cell.mDesiredState = Engine::EWorldPartitionCellState::Unloaded;
			mRuntimeCells.emplace(Desc.mIndex, std::move(Cell));
		}

		mPartitionActive = true;
		MACAW_LOG(LogWorldPartition, Log, "[WorldPartition] Initialized grid with {} cells (CellSize={}, Activation={}, Load={}, Unload={})",
			mRuntimeCells.size(), mSettings.mCellSize, mSettings.mActivationRange, mSettings.mLoadRange, mSettings.mUnloadRange);

		return true;
	}

	bool UWorldPartitionSubsystem::LoadInitialCellsAtPosition(const FVector& Position, Core::FString& OutError) {
		OutError.clear();

		Engine::UWorld* World{GetWorld()};

		if (!mPartitionActive || World == nullptr) {
			return true;
		}

		const Core::TArray<Engine::FCellIndex> InitialCells{mGrid.QueryCellsInRadiusXY(Position, mSettings.mActivationRange)};
		// 각 셀은 콘텐츠 바운드와 초기 위치의 거리만으로 독립 활성화
		const Core::TArray<Engine::FCellIndex>& RequiredCells{InitialCells};

		Uint32 ActivatedCount{};

		for (const Engine::FCellIndex& Index : RequiredCells) {
			const Core::TMap<Engine::FCellIndex, FRuntimeCell, Engine::FCellIndexHash>::iterator Found{mRuntimeCells.find(Index)};

			if (Found == mRuntimeCells.end()) {
				continue;
			}

			FRuntimeCell& Cell{Found->second};

			if (Cell.mState == Engine::EWorldPartitionCellState::Activated) {
				continue;
			}

			if (Cell.mLoadJob != nullptr) {
				Cell.mLoadJob->Cancel();
				Cell.mLoadJob.reset();
			}

			if (Cell.mStagedLevel == nullptr) {
				const std::filesystem::path CellPath{mGeneratedDir / Core::FilePath::FromUtf8(Cell.mDesc.mFilePath)};
				Core::FString CellError{};

				if (!Engine::FCellSerializer::LoadCellSync(CellPath, World, Cell.mStagedLevel, CellError)) {
					Cell.mState = Engine::EWorldPartitionCellState::Failed;
					Cell.mError = CellError;
					MACAW_LOG(LogWorldPartition, Warning, "[WorldPartition] Initial cell ({}, {}) load failed: {}", Index.X, Index.Y, CellError);
					continue;
				}
			}

			if (ActivateStagedCell(Cell)) {
				++ActivatedCount;
			}
		}

		if (ActivatedCount > 0u) {
			RebindWorldObjectReferences();
			World->SendAllEndOfFrameUpdates();
		}

		MACAW_LOG(LogWorldPartition, Log, "[WorldPartition] Initial cells activated at ({:.1f}, {:.1f}): {} cells", Position.x, Position.y, ActivatedCount);

		return true;
	}

	bool UWorldPartitionSubsystem::PrepareLocationForTeleport(const FVector& TargetLocation, Core::FString& OutError) {
		Engine::FStreamingSource TeleportSource{};
		TeleportSource.mName = "TeleportTarget";
		TeleportSource.mPosition = TargetLocation;
		TeleportSource.mActivationRange = mSettings.mActivationRange;
		TeleportSource.mLoadRange = mSettings.mLoadRange;
		TeleportSource.mUnloadRange = mSettings.mUnloadRange;
		TeleportSource.mPriority = 10;
		TeleportSource.mEnabled = true;
		AddStreamingSource(TeleportSource);

		const bool Prepared{LoadInitialCellsAtPosition(TargetLocation, OutError)};
		RemoveStreamingSource("TeleportTarget");

		return Prepared;
	}

	bool UWorldPartitionSubsystem::QueryActivationProgressAtPosition(const FVector& TargetLocation, Uint32& OutActivatedCount, Uint32& OutRequiredCount) const {
		OutActivatedCount = 0u;
		OutRequiredCount = 0u;

		if (!mPartitionActive) {
			return false;
		}

		const Core::TArray<Engine::FCellIndex> RequiredCells{mGrid.QueryCellsInRadiusXY(TargetLocation, mSettings.mActivationRange)};
		OutRequiredCount = static_cast<Uint32>(RequiredCells.size());

		for (const Engine::FCellIndex& Index : RequiredCells) {
			const Core::TMap<Engine::FCellIndex, FRuntimeCell, Engine::FCellIndexHash>::const_iterator Found{mRuntimeCells.find(Index)};
			if (Found != mRuntimeCells.end() && Found->second.mState == Engine::EWorldPartitionCellState::Activated) {
				++OutActivatedCount;
			}
		}

		return true;
	}

	void UWorldPartitionSubsystem::UpdateStreaming(float) {
		if (!mPartitionActive || GetWorld() == nullptr) {
			return;
		}

		const std::chrono::steady_clock::time_point StartTime{std::chrono::steady_clock::now()};

		UpdateStreamingSources();
		CalculateDesiredCellStates();
		PropagateCellDependencies();
		RequestCellLoads();
		ProcessStreamingJobs(mSettings.mStreamingBudgetMs);
		RequestCellActivations();
		RequestCellDeactivationsAndUnloads();

		mLastStreamingTimeMs = static_cast<float>(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - StartTime).count());
	}

	bool UWorldPartitionSubsystem::IsPartitionActive() const {
		return mPartitionActive;
	}

	bool UWorldPartitionSubsystem::IsStreamingPaused() const {
		return mStreamingPaused;
	}

	void UWorldPartitionSubsystem::SetStreamingPaused(bool Paused) {
		mStreamingPaused = Paused;
	}

	void UWorldPartitionSubsystem::AddStreamingSource(const Engine::FStreamingSource& Source) {
		for (Engine::FStreamingSource& Existing : mStreamingSources) {
			if (!Source.mName.empty() && Existing.mName == Source.mName) {
				Existing = Source;

				return;
			}
		}

		mStreamingSources.push_back(Source);
	}

	void UWorldPartitionSubsystem::RemoveStreamingSource(const Core::FString& Name) {
		std::erase_if(mStreamingSources, [&Name](const Engine::FStreamingSource& Source) {
			return Source.mName == Name;
		});
	}

	bool UWorldPartitionSubsystem::ForceLoadCell(const Engine::FCellIndex& Index) {
		const Core::TMap<Engine::FCellIndex, FRuntimeCell, Engine::FCellIndexHash>::iterator Found{mRuntimeCells.find(Index)};

		if (Found == mRuntimeCells.end()) {
			return false;
		}

		Found->second.mForcedUnloaded = false;
		Found->second.mForcedLoaded = true;

		if (Found->second.mState == Engine::EWorldPartitionCellState::Failed) {
			Found->second.mState = Engine::EWorldPartitionCellState::Unloaded;
			Found->second.mError.clear();
		}

		return true;
	}

	bool UWorldPartitionSubsystem::ForceUnloadCell(const Engine::FCellIndex& Index, bool AllowPlayerCell) {
		const Core::TMap<Engine::FCellIndex, FRuntimeCell, Engine::FCellIndexHash>::iterator Found{mRuntimeCells.find(Index)};

		if (Found == mRuntimeCells.end()) {
			return false;
		}

		if (!AllowPlayerCell && !mStreamingSources.empty()) {
			const Engine::FCellIndex PlayerCell{Engine::FWorldPartitionGrid::ComputeCellIndex(mStreamingSources.front().mPosition, mSettings.mGridOrigin, mSettings.mCellSize)};

			if (PlayerCell == Index) {
				return false;
			}
		}

		Found->second.mForcedLoaded = false;
		Found->second.mForcedUnloaded = true;

		return true;
	}

	void UWorldPartitionSubsystem::ClearCellOverrides(const Engine::FCellIndex& Index) {
		const Core::TMap<Engine::FCellIndex, FRuntimeCell, Engine::FCellIndexHash>::iterator Found{mRuntimeCells.find(Index)};

		if (Found != mRuntimeCells.end()) {
			Found->second.mForcedLoaded = false;
			Found->second.mForcedUnloaded = false;
		}
	}

	Engine::UWorldPartitionSubsystem::FRuntimeStats UWorldPartitionSubsystem::GetRuntimeStats() const {
		FRuntimeStats Stats{};
		Stats.mTotalCells = static_cast<Uint32>(mRuntimeCells.size());
		Stats.mLastStreamingTimeMs = mLastStreamingTimeMs;

		for (const auto& Entry : mRuntimeCells) {
			const FRuntimeCell& Cell{Entry.second};

			switch (Cell.mState) {
				case Engine::EWorldPartitionCellState::Unloaded:
					++Stats.mUnloadedCells;
					break;
				case Engine::EWorldPartitionCellState::Loading:
					++Stats.mLoadingCells;
					++Stats.mPendingJobs;
					break;
				case Engine::EWorldPartitionCellState::Loaded:
					++Stats.mLoadedCells;
					break;
				case Engine::EWorldPartitionCellState::Activating:
					++Stats.mActivatingCells;
					break;
				case Engine::EWorldPartitionCellState::Activated:
					++Stats.mActivatedCells;
					if (Cell.mLoadedLevel != nullptr) {
						Stats.mActiveActors += static_cast<Uint32>(Cell.mLoadedLevel->GetActors().size());
					}
					break;
				case Engine::EWorldPartitionCellState::Deactivating:
					++Stats.mDeactivatingCells;
					break;
				case Engine::EWorldPartitionCellState::Unloading:
					++Stats.mUnloadingCells;
					break;
				case Engine::EWorldPartitionCellState::Failed:
					++Stats.mFailedCells;
					break;
			}
		}

		return Stats;
	}

	const Engine::FWorldPartitionManifest& UWorldPartitionSubsystem::GetManifest() const {
		return mManifest;
	}

	const Engine::FWorldPartitionGrid& UWorldPartitionSubsystem::GetGrid() const {
		return mGrid;
	}

	const Core::TMap<Engine::FCellIndex, Engine::UWorldPartitionSubsystem::FRuntimeCell, Engine::FCellIndexHash>& UWorldPartitionSubsystem::GetRuntimeCells() const {
		return mRuntimeCells;
	}

	const Core::TArray<Engine::FStreamingSource>& UWorldPartitionSubsystem::GetStreamingSources() const {
		return mStreamingSources;
	}

	void UWorldPartitionSubsystem::UpdateStreamingSources() {
		Engine::UWorld* World{GetWorld()};

		if (World == nullptr) {
			return;
		}

		FVector SourcePosition{};
		bool HasPrimaryPosition{};

		// 현재 활성 카메라가 비추는 대상을 최우선 스트리밍 기준으로 사용
		if (const Engine::UCameraComponent* Camera{World->GetActiveCamera()}) {
			if (const Engine::AActor* CameraOwner{Camera->GetOwner()}) {
				SourcePosition = CameraOwner->GetActorLocation();
			} else {
				SourcePosition = Camera->GetTransform().mLocation;
			}

			HasPrimaryPosition = true;
		}

		if (!HasPrimaryPosition) {
			if (const Engine::APlayerController* Controller{World->GetFirstPlayerController()}) {
				if (const Engine::APawn* Pawn{Controller->GetPawn()}) {
					SourcePosition = Pawn->GetActorLocation();
					HasPrimaryPosition = true;
				}
			}
		}

		if (!HasPrimaryPosition) {
			if (const Engine::AActor* InputTarget{World->GetInputTarget()}) {
				SourcePosition = InputTarget->GetActorLocation();
				HasPrimaryPosition = true;
			}
		}

		if (!HasPrimaryPosition) {
			return;
		}

		if (mHasPreviousPlayerPosition) {
			const FVector Delta{SourcePosition.x - mPreviousPlayerPosition.x, SourcePosition.y - mPreviousPlayerPosition.y, 0.0f};
			const float LengthSquared{Delta.x * Delta.x + Delta.y * Delta.y};

			if (LengthSquared > 0.0001f) {
				const float InvLength{1.0f / std::sqrt(LengthSquared)};
				mPlayerForwardXY = {Delta.x * InvLength, Delta.y * InvLength, 0.0f};
			}
		}

		mPreviousPlayerPosition = SourcePosition;
		mHasPreviousPlayerPosition = true;

		Engine::FStreamingSource Primary{};
		Primary.mName = "Player";
		Primary.mPosition = SourcePosition;
		Primary.mActivationRange = mSettings.mActivationRange;
		Primary.mLoadRange = mSettings.mLoadRange;
		Primary.mUnloadRange = mSettings.mUnloadRange;
		Primary.mPriority = 1;
		Primary.mEnabled = true;

		bool Updated{};

		for (Engine::FStreamingSource& Existing : mStreamingSources) {
			if (Existing.mName == "Player") {
				Existing = Primary;
				Updated = true;
				break;
			}
		}

		if (!Updated) {
			mStreamingSources.insert(mStreamingSources.begin(), Primary);
		}
	}

	void UWorldPartitionSubsystem::CalculateDesiredCellStates() {
		for (auto& Entry : mRuntimeCells) {
			Entry.second.mDesiredState = Entry.second.mForcedLoaded ? Engine::EWorldPartitionCellState::Activated : Engine::EWorldPartitionCellState::Unloaded;
			Entry.second.mLastDistanceSquared = std::numeric_limits<float>::max();
		}

		const float ActivationHysteresis{std::min(mSettings.mCellSize * 0.25f, std::max(4.0f, (mSettings.mLoadRange - mSettings.mActivationRange) * 0.5f))};

		for (const Engine::FStreamingSource& Source : mStreamingSources) {
			if (!Source.mEnabled) {
				continue;
			}

			const float ActSq{Source.mActivationRange * Source.mActivationRange};
			const float DeactRange{std::min(Source.mLoadRange, Source.mActivationRange + ActivationHysteresis)};
			const float DeactSq{DeactRange * DeactRange};
			const float LoadSq{Source.mLoadRange * Source.mLoadRange};
			const float UnloadSq{Source.mUnloadRange * Source.mUnloadRange};

			// 전체 셀을 선형 탐색하지 않고 소스 반경 내 셀만 공간 해시로 조회
			const Core::TArray<Engine::FCellIndex> CandidateCells{mGrid.QueryCellsInRadiusXY(Source.mPosition, Source.mUnloadRange)};

			for (const Engine::FCellIndex& Index : CandidateCells) {
				const Core::TMap<Engine::FCellIndex, FRuntimeCell, Engine::FCellIndexHash>::iterator Found{mRuntimeCells.find(Index)};

				if (Found == mRuntimeCells.end()) {
					continue;
				}

				FRuntimeCell& Cell{Found->second};

				if (Cell.mForcedUnloaded) {
					Cell.mDesiredState = Engine::EWorldPartitionCellState::Unloaded;
					continue;
				}

				const float DistSq{Engine::FWorldPartitionGrid::ComputeDistanceSquaredXY(Source.mPosition, Cell.mDesc.mBounds)};

				if (DistSq < Cell.mLastDistanceSquared) {
					Cell.mLastDistanceSquared = DistSq;
				}

				Engine::EWorldPartitionCellState CandidateState{Engine::EWorldPartitionCellState::Unloaded};

				if (DistSq <= ActSq) {
					CandidateState = Engine::EWorldPartitionCellState::Activated;
				} else if (Cell.mState == Engine::EWorldPartitionCellState::Activated && DistSq <= DeactSq) {
					CandidateState = Engine::EWorldPartitionCellState::Activated;
				} else if (DistSq <= LoadSq) {
					CandidateState = Engine::EWorldPartitionCellState::Loaded;
				} else if (DistSq <= UnloadSq && (Cell.mState == Engine::EWorldPartitionCellState::Loading || Cell.mState == Engine::EWorldPartitionCellState::Loaded || Cell.mState == Engine::EWorldPartitionCellState::Activating || Cell.mState == Engine::EWorldPartitionCellState::Activated)) {
					CandidateState = Engine::EWorldPartitionCellState::Loaded;
				}

				if (StateRank(CandidateState) > StateRank(Cell.mDesiredState)) {
					Cell.mDesiredState = CandidateState;
				}
			}
		}
	}

	void UWorldPartitionSubsystem::PropagateCellDependencies() {
		// 셀 간 연쇄 전파 없이 각 셀의 콘텐츠 바운드와 스트리밍 소스 거리만으로 독립 결정
	}

	void UWorldPartitionSubsystem::RequestCellLoads() {
		Int32 ActiveJobCount{};
		Core::TArray<FRuntimeCell*> Candidates{};

		for (auto& Entry : mRuntimeCells) {
			FRuntimeCell& Cell{Entry.second};

			if (Cell.mState == Engine::EWorldPartitionCellState::Loading) {
				++ActiveJobCount;
			} else if (Cell.mState == Engine::EWorldPartitionCellState::Unloaded && StateRank(Cell.mDesiredState) > 0) {
				Candidates.push_back(&Cell);
			}
		}

		if (Candidates.empty() || ActiveJobCount >= mSettings.mMaxConcurrentLoadJobs) {
			return;
		}

		// 우선순위가 가장 높은 활성 스트리밍 소스를 기준으로 로딩 순서를 결정
		const Engine::FStreamingSource* FocusSource{};

		for (const Engine::FStreamingSource& Source : mStreamingSources) {
			if (!Source.mEnabled) {
				continue;
			}

			if (FocusSource == nullptr || Source.mPriority > FocusSource->mPriority) {
				FocusSource = &Source;
			}
		}

		const bool HasFocus{FocusSource != nullptr};
		const FVector FocusPos{HasFocus ? FocusSource->mPosition : FVector{}};
		const Engine::FCellIndex FocusCell{HasFocus ? Engine::FWorldPartitionGrid::ComputeCellIndex(FocusPos, mSettings.mGridOrigin, mSettings.mCellSize) : Engine::FCellIndex{}};
		const bool UsePlayerForward{HasFocus && FocusSource->mName == "Player"};

		// 플레이어 셀, 활성화 대상, 진행 방향, 최단 거리 순으로 로딩 우선순위를 정렬
		std::sort(Candidates.begin(), Candidates.end(), [HasFocus, FocusPos, FocusCell, UsePlayerForward, Forward = mPlayerForwardXY](const FRuntimeCell* Left, const FRuntimeCell* Right) {
			const bool LeftFocus{HasFocus && Left->mDesc.mIndex == FocusCell};
			const bool RightFocus{HasFocus && Right->mDesc.mIndex == FocusCell};

			if (LeftFocus != RightFocus) {
				return LeftFocus;
			}

			const Int32 LeftRank{StateRank(Left->mDesiredState)};
			const Int32 RightRank{StateRank(Right->mDesiredState)};

			if (LeftRank != RightRank) {
				return LeftRank > RightRank;
			}

			float LeftScore{HasFocus ? Engine::FWorldPartitionGrid::ComputeDistanceSquaredXY(FocusPos, Left->mDesc.mBounds) : Left->mLastDistanceSquared};
			float RightScore{HasFocus ? Engine::FWorldPartitionGrid::ComputeDistanceSquaredXY(FocusPos, Right->mDesc.mBounds) : Right->mLastDistanceSquared};

			if (UsePlayerForward && (Forward.x != 0.0f || Forward.y != 0.0f)) {
				const FVector LeftCenter{(Left->mDesc.mBounds.mMinimum + Left->mDesc.mBounds.mMaximum) * 0.5f};
				const FVector RightCenter{(Right->mDesc.mBounds.mMinimum + Right->mDesc.mBounds.mMaximum) * 0.5f};
				const float LeftDot{(LeftCenter.x - FocusPos.x) * Forward.x + (LeftCenter.y - FocusPos.y) * Forward.y};
				const float RightDot{(RightCenter.x - FocusPos.x) * Forward.x + (RightCenter.y - FocusPos.y) * Forward.y};

				if (LeftDot > 0.0f) {
					LeftScore *= 0.85f;
				}

				if (RightDot > 0.0f) {
					RightScore *= 0.85f;
				}
			}

			return LeftScore < RightScore;
		});

		for (FRuntimeCell* Cell : Candidates) {
			if (ActiveJobCount >= mSettings.mMaxConcurrentLoadJobs) {
				break;
			}

			const std::filesystem::path CellPath{mGeneratedDir / Core::FilePath::FromUtf8(Cell->mDesc.mFilePath)};
			std::unique_ptr<Engine::FCellLoadJob> Job{std::make_unique<Engine::FCellLoadJob>()};

			if (!Job->Start(Cell->mDesc.mIndex, CellPath)) {
				Cell->mState = Engine::EWorldPartitionCellState::Failed;
				Cell->mError = Job->GetError();
				continue;
			}

			Cell->mLoadJob = std::move(Job);
			Cell->mLoadProgress = 0.05f;
			Cell->mError.clear();
			Cell->mState = Engine::EWorldPartitionCellState::Loading;
			++ActiveJobCount;
		}
	}

	void UWorldPartitionSubsystem::ProcessStreamingJobs(float TotalBudgetMs) {
		Engine::UWorld* World{GetWorld()};

		if (World == nullptr) {
			return;
		}

		Core::TArray<FRuntimeCell*> LoadingCells{};

		for (auto& Entry : mRuntimeCells) {
			FRuntimeCell& Cell{Entry.second};

			if (Cell.mState != Engine::EWorldPartitionCellState::Loading) {
				continue;
			}

			// 로딩 도중 이동 방향 전환으로 범위 밖이 되면 작업을 안전하게 취소
			if (Cell.mDesiredState == Engine::EWorldPartitionCellState::Unloaded) {
				if (Cell.mLoadJob != nullptr) {
					Cell.mLoadJob->Cancel();
					Cell.mLoadJob.reset();
				}

				Cell.mLoadProgress = 0.0f;
				Cell.mState = Engine::EWorldPartitionCellState::Unloaded;
				continue;
			}

			LoadingCells.push_back(&Cell);
		}

		std::sort(LoadingCells.begin(), LoadingCells.end(), [](const FRuntimeCell* Left, const FRuntimeCell* Right) {
			const Int32 LeftRank{StateRank(Left->mDesiredState)};
			const Int32 RightRank{StateRank(Right->mDesiredState)};

			if (LeftRank != RightRank) {
				return LeftRank > RightRank;
			}

			return Left->mLastDistanceSquared < Right->mLastDistanceSquared;
		});

		double RemainingBudgetMs{static_cast<double>(std::max(0.25f, TotalBudgetMs))};

		for (FRuntimeCell* Cell : LoadingCells) {
			if (Cell->mLoadJob == nullptr) {
				Cell->mState = Engine::EWorldPartitionCellState::Failed;
				Cell->mError = "Missing cell load job";
				continue;
			}

			Cell->mLoadJob->Step(World, RemainingBudgetMs);
			Cell->mLoadProgress = Cell->mLoadJob->GetProgress();

			if (Cell->mLoadJob->HasFailed()) {
				Cell->mError = Cell->mLoadJob->GetError();
				Cell->mLoadJob.reset();
				Cell->mState = Engine::EWorldPartitionCellState::Failed;
				MACAW_LOG(LogWorldPartition, Warning, "[WorldPartition] Cell ({}, {}) failed: {}", Cell->mDesc.mIndex.X, Cell->mDesc.mIndex.Y, Cell->mError);
			} else if (Cell->mLoadJob->IsReady()) {
				Cell->mStagedLevel = Cell->mLoadJob->TakeLevel();
				Cell->mLoadJob.reset();
				Cell->mLoadProgress = 1.0f;
				Cell->mState = Engine::EWorldPartitionCellState::Loaded;
			}

			if (RemainingBudgetMs <= 0.0) {
				break;
			}
		}
	}

	void UWorldPartitionSubsystem::RequestCellActivations() {
		bool AnyActivated{};

		for (auto& Entry : mRuntimeCells) {
			FRuntimeCell& Cell{Entry.second};

			if (Cell.mState == Engine::EWorldPartitionCellState::Loaded && Cell.mDesiredState == Engine::EWorldPartitionCellState::Activated) {
				if (ActivateStagedCell(Cell)) {
					AnyActivated = true;
				}
			}
		}

		if (AnyActivated) {
			RebindWorldObjectReferences();

			if (Engine::UWorld* World{GetWorld()}) {
				World->SendAllEndOfFrameUpdates();
			}
		}
	}

	void UWorldPartitionSubsystem::RequestCellDeactivationsAndUnloads() {
		bool AnyUnloaded{};

		for (auto& Entry : mRuntimeCells) {
			FRuntimeCell& Cell{Entry.second};

			if (Cell.mState == Engine::EWorldPartitionCellState::Activated && Cell.mDesiredState == Engine::EWorldPartitionCellState::Unloaded) {
				UnloadCellImmediate(Cell);
				AnyUnloaded = true;
			} else if (Cell.mState == Engine::EWorldPartitionCellState::Loaded && Cell.mDesiredState == Engine::EWorldPartitionCellState::Unloaded) {
				UnloadCellImmediate(Cell);
				AnyUnloaded = true;
			}
		}

		if (AnyUnloaded) {
			PruneUnusedWorldAssets();
		}
	}

	void UWorldPartitionSubsystem::RebindWorldObjectReferences() {
		Engine::UWorld* World{GetWorld()};

		if (World == nullptr) {
			return;
		}

		CoreUObject::FObjectGuidMap WorldObjects{};
		World->CollectWorldGuidMap(WorldObjects);

		for (const auto& Entry : WorldObjects) {
			if (Entry.second != nullptr) {
				Entry.second->GetClass()->BindClassObjectReferences(Entry.second, WorldObjects);
			}
		}
	}

	void UWorldPartitionSubsystem::PruneUnusedWorldAssets() {
		Engine::UWorld* World{GetWorld()};

		// 에디터 월드나 UI 리소스를 건드리지 않도록 단독 게임 실행에서만 미사용 메시를 회수
		if (World == nullptr || World->GetWorldType() != Engine::EWorldType::Game || World->GetAssets() == nullptr) {
			return;
		}

		Core::TArray<const CoreUObject::UObject*> ActiveMeshAssets{};

		for (const Engine::ULevel* Level : World->GetActiveLevels()) {
			if (Level == nullptr) {
				continue;
			}

			for (const auto& Actor : Level->GetActors()) {
				if (Actor == nullptr || Actor->IsPendingDestroy()) {
					continue;
				}

				for (const auto& Component : Actor->GetComponents()) {
					if (const Engine::UStaticMeshComponent* StaticMeshComp{CoreUObject::Cast<Engine::UStaticMeshComponent>(Component.get())}) {
						if (const Asset::UStaticMesh* Mesh{StaticMeshComp->GetStaticMesh()}) {
							ActiveMeshAssets.push_back(Mesh);
						}
					} else if (const Engine::USkeletalMeshComponent* SkeletalMeshComp{CoreUObject::Cast<Engine::USkeletalMeshComponent>(Component.get())}) {
						if (const Asset::USkeletalMesh* Mesh{SkeletalMeshComp->GetSkeletalMesh()}) {
							ActiveMeshAssets.push_back(Mesh);
						}
					}
				}
			}
		}

		World->GetAssets()->PruneUnusedMeshes(ActiveMeshAssets);
	}

	bool UWorldPartitionSubsystem::ActivateStagedCell(Engine::UWorldPartitionSubsystem::FRuntimeCell& Cell) {
		Engine::UWorld* World{GetWorld()};

		if (World == nullptr || Cell.mStagedLevel == nullptr) {
			Cell.mState = Engine::EWorldPartitionCellState::Failed;
			Cell.mError = "Staged level is missing";

			return false;
		}

		Cell.mState = Engine::EWorldPartitionCellState::Activating;
		Engine::ULevel* RawLevel{Cell.mStagedLevel.get()};

		if (!World->AddStreamingLevel(std::move(Cell.mStagedLevel))) {
			Cell.mState = Engine::EWorldPartitionCellState::Failed;
			Cell.mError = "Failed to add streaming level to world";

			return false;
		}

		Cell.mLoadedLevel = RawLevel;
		Cell.mState = Engine::EWorldPartitionCellState::Activated;

		return true;
	}

	void UWorldPartitionSubsystem::UnloadCellImmediate(Engine::UWorldPartitionSubsystem::FRuntimeCell& Cell) {
		Engine::UWorld* World{GetWorld()};

		if (Cell.mLoadJob != nullptr) {
			Cell.mLoadJob->Cancel();
			Cell.mLoadJob.reset();
		}

		if (Cell.mLoadedLevel != nullptr && World != nullptr) {
			Cell.mState = Engine::EWorldPartitionCellState::Deactivating;
			World->RemoveStreamingLevel(Cell.mLoadedLevel);
			Cell.mLoadedLevel = nullptr;
		}

		Cell.mState = Engine::EWorldPartitionCellState::Unloading;
		Cell.mStagedLevel.reset();
		Cell.mLoadProgress = 0.0f;
		Cell.mState = Engine::EWorldPartitionCellState::Unloaded;
	}

}
