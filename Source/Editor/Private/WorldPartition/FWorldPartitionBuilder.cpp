#include "WorldPartition/FWorldPartitionBuilder.h"
#include "Core/FilePath.h"
#include "Core/GuidHash.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Editor/FEditorContext.h"
#include "Engine/AActor.h"
#include "Engine/AAmbientLightActor.h"
#include "Engine/ACharacter.h"
#include "Engine/ADirectionalLightActor.h"
#include "Engine/AExponentionFogActor.h"
#include "Engine/AGameMode.h"
#include "Engine/AHUD.h"
#include "Engine/ALevelSequenceActor.h"
#include "Engine/ALevelTransitionVolume.h"
#include "Engine/ATeleportVolume.h"
#include "Engine/APawn.h"
#include "Engine/APlayerCameraManager.h"
#include "Engine/APlayerController.h"
#include "Engine/APlayerStart.h"
#include "Engine/ASkyAtmosphereActor.h"
#include "Engine/ASkyDomeActor.h"
#include "Engine/AWindSourceActor.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Component/UMovementComponent.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/FWorldContext.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/ALandscapeStreamingProxy.h"
#include "Engine/Navigation/ANavMeshBoundsVolume.h"
#include "Engine/Navigation/ANavigationData.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include "Engine/UWorldSettings.h"
#include "Engine/WorldPartition/FCellSerializer.h"

#include <algorithm>
#include <chrono>
#include <unordered_set>

namespace Editor {

	namespace {
		DEFINE_LOG_CATEGORY_STATIC(LogWorldPartitionBuilder, Log, All);

		Core::FString MakeBuildId(Uint64 ContentHash) {
			const std::chrono::system_clock::time_point Now{std::chrono::system_clock::now()};
			const std::time_t RawTime{std::chrono::system_clock::to_time_t(Now)};
			std::tm LocalTime{};
			localtime_s(&LocalTime, &RawTime);
			char Buffer[64]{};
			std::snprintf(Buffer, sizeof(Buffer), "%04d%02d%02d_%02d%02d%02d_%llx",
				LocalTime.tm_year + 1900, LocalTime.tm_mon + 1, LocalTime.tm_mday,
				LocalTime.tm_hour, LocalTime.tm_min, LocalTime.tm_sec,
				static_cast<unsigned long long>(ContentHash & 0xFFFFull));

			return Core::FString{Buffer};
		}

		Uint64 ComputeDirectoryBytes(const std::filesystem::path& Directory) {
			Uint64 TotalBytes{};
			std::error_code Code{};

			for (const std::filesystem::directory_entry& Entry : std::filesystem::recursive_directory_iterator(Directory, Code)) {
				if (Code) {
					break;
				}

				if (Entry.is_regular_file(Code)) {
					TotalBytes += Entry.file_size(Code);
				}
			}

			return TotalBytes;
		}
	}

	bool FWorldPartitionBuilder::ShouldForcePersistent(const Engine::AActor& Actor, float CellSize) {
		if (!Actor.IsSpatiallyLoaded()) {
			return true;
		}

		if (CoreUObject::Cast<Engine::AGameMode>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::APlayerController>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::APlayerStart>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::APawn>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::ACharacter>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::APlayerCameraManager>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::AHUD>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::ADirectionalLightActor>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::AAmbientLightActor>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::ASkyAtmosphereActor>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::ASkyDomeActor>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::AExponentionFogActor>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::AWindSourceActor>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::ALandscape>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::ALevelSequenceActor>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::ALevelTransitionVolume>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::ATeleportVolume>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::ANavigationData>(&Actor) != nullptr
			|| CoreUObject::Cast<Engine::ANavMeshBoundsVolume>(&Actor) != nullptr) {
			return true;
		}

		// 이동 컴포넌트나 물리 시뮬레이션을 사용하는 동적 액터는 영속 레벨에 유지
		for (const auto& Component : Actor.GetComponents()) {
			if (Component == nullptr) {
				continue;
			}

			if (CoreUObject::Cast<Engine::UMovementComponent>(Component.get()) != nullptr) {
				return true;
			}

			if (const Engine::UPrimitiveComponent* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(Component.get())}) {
				if (Primitive->GetBodyInstance().ShouldSimulatePhysics()) {
					return true;
				}
			}
		}

		// 지형 스트리밍 프록시는 격자 크기를 초과하더라도 공간 셀로 유지
		if (CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(&Actor) != nullptr) {
			return false;
		}

		// 셀 크기의 네 배를 넘는 초대형 액터는 경계 누락 방지를 위해 영속 레벨로 분류
		FBox Bounds{};

		if (Actor.ComputeActorWorldBounds(Bounds)) {
			const float SpanX{Bounds.mMaximum.x - Bounds.mMinimum.x};
			const float SpanY{Bounds.mMaximum.y - Bounds.mMinimum.y};
			const float OversizeLimit{std::max(CellSize, 4.0f) * 4.0f};

			if (SpanX > OversizeLimit || SpanY > OversizeLimit) {
				return true;
			}
		}

		return false;
	}

	bool FWorldPartitionBuilder::AnalyzeActors(const Engine::UWorld& EditorWorld, const Engine::FWorldPartitionSettings& Settings, Core::TArray<Engine::FWorldPartitionActorDesc>& OutDescriptors, Engine::FWorldPartitionGrid& OutGrid, Core::TArray<Core::FString>& OutWarnings) {
		OutDescriptors.clear();
		OutGrid.Clear();
		OutWarnings.clear();
		OutGrid.Configure(Settings.mGridOrigin, Settings.mCellSize);

		const Engine::ULevel* PersistentLevel{EditorWorld.GetPersistentLevel()};

		if (PersistentLevel == nullptr) {
			return false;
		}

		std::unordered_set<Core::FGuid, Core::FGuidHash> SeenGuids{};
		Core::TMap<Core::FGuid, std::size_t, Core::FGuidHash> ActorDescIndexByGuid{};
		Core::TMap<Core::FGuid, Core::TArray<Engine::FCellIndex>, Core::FGuidHash> OverlapCellsByActor{};
		const Engine::AActor* ActiveCameraOwner{EditorWorld.GetActiveCamera() != nullptr ? EditorWorld.GetActiveCamera()->GetOwner() : nullptr};
		const Engine::AActor* InputTarget{EditorWorld.GetInputTarget()};

		for (const auto& ActorPtr : PersistentLevel->GetActors()) {
			if (ActorPtr == nullptr || ActorPtr->IsPendingDestroy()) {
				continue;
			}

			const Engine::AActor& Actor{*ActorPtr};

			if (!SeenGuids.insert(Actor.GetGuid()).second) {
				OutWarnings.push_back("Duplicate actor GUID detected: " + Actor.GetName());
				continue;
			}

			Engine::FWorldPartitionActorDesc Desc{};
			Desc.mActorGuid = Actor.GetGuid();
			Desc.mActorName = Actor.GetName();
			Desc.mClassName = Actor.GetClass()->GetName();
			Desc.mTransform = Actor.GetActorTransform();
			Desc.mHasValidBounds = Actor.ComputeActorWorldBounds(Desc.mBounds);

			bool ForcePersistent{ShouldForcePersistent(Actor, Settings.mCellSize)};

			// 월드의 활성 카메라나 입력 대상으로 직접 참조된 액터는 영속 레벨에 보존
			if (&Actor == ActiveCameraOwner || &Actor == InputTarget) {
				ForcePersistent = true;
			}

			Desc.mIsSpatiallyLoaded = !ForcePersistent;

			// 컴포넌트 부착 부모와 지형 루트 참조를 수집
			for (const auto& Component : Actor.GetComponents()) {
				if (const Engine::USceneComponent* SceneComp{CoreUObject::Cast<Engine::USceneComponent>(Component.get())}) {
					if (const Engine::USceneComponent* Parent{SceneComp->GetAttachParent()}; Parent != nullptr && Parent->GetOwner() != nullptr && Parent->GetOwner() != &Actor) {
						const Core::FGuid ParentGuid{Parent->GetOwner()->GetGuid()};

						if (std::find(Desc.mReferencedActors.begin(), Desc.mReferencedActors.end(), ParentGuid) == Desc.mReferencedActors.end()) {
							Desc.mReferencedActors.push_back(ParentGuid);
						}
					}
				}
			}

			if (const Engine::ALandscapeStreamingProxy* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(&Actor)}) {
				if (const Engine::ALandscape* RootLandscape{Proxy->GetLandscapeActor().Get()}) {
					const Core::FGuid RootGuid{RootLandscape->GetGuid()};

					if (std::find(Desc.mReferencedActors.begin(), Desc.mReferencedActors.end(), RootGuid) == Desc.mReferencedActors.end()) {
						Desc.mReferencedActors.push_back(RootGuid);
					}
				} else {
					OutWarnings.push_back("LandscapeStreamingProxy has no valid root ALandscape: " + Actor.GetName());
				}
			}

			if (Desc.mIsSpatiallyLoaded) {
				const FVector Center{Desc.mHasValidBounds ? ((Desc.mBounds.mMinimum + Desc.mBounds.mMaximum) * 0.5f) : Desc.mTransform.mLocation};
				Desc.mOwnerCell = Engine::FWorldPartitionGrid::ComputeCellIndex(Center, Settings.mGridOrigin, Settings.mCellSize);

				if (Desc.mHasValidBounds) {
					OverlapCellsByActor[Desc.mActorGuid] = OutGrid.GetOverlappingCellIndices(Desc.mBounds);
				}
			}

			ActorDescIndexByGuid[Desc.mActorGuid] = OutDescriptors.size();
			OutDescriptors.push_back(std::move(Desc));
		}

		// 셀 간 강한 부착 참조가 있는 액터는 소유 셀을 맞추거나 경고를 출력
		for (Engine::FWorldPartitionActorDesc& Desc : OutDescriptors) {
			if (!Desc.mIsSpatiallyLoaded) {
				continue;
			}

			for (const Core::FGuid& RefGuid : Desc.mReferencedActors) {
				const Core::TMap<Core::FGuid, std::size_t, Core::FGuidHash>::const_iterator Found{ActorDescIndexByGuid.find(RefGuid)};

				if (Found == ActorDescIndexByGuid.end()) {
					continue;
				}

				const Engine::FWorldPartitionActorDesc& Target{OutDescriptors[Found->second]};

				if (Target.mIsSpatiallyLoaded && !(Target.mOwnerCell == Desc.mOwnerCell)) {
					OutWarnings.push_back("Cross-cell reference grouped into parent cell: " + Desc.mActorName + " to " + Target.mActorName);
					Desc.mOwnerCell = Target.mOwnerCell;
				}
			}
		}

		// 비어 있지 않은 셀만 희소 격자에 등록하고 중복 없이 액터 GUID 배정
		for (const Engine::FWorldPartitionActorDesc& Desc : OutDescriptors) {
			if (!Desc.mIsSpatiallyLoaded) {
				continue;
			}

			Engine::FWorldPartitionCellDesc* Cell{OutGrid.FindCellMutable(Desc.mOwnerCell)};

			if (Cell == nullptr) {
				Engine::FWorldPartitionCellDesc NewCell{};
				NewCell.mIndex = Desc.mOwnerCell;
				NewCell.mBounds = Engine::FWorldPartitionGrid::ComputeCellBounds(Desc.mOwnerCell, Settings.mGridOrigin, Settings.mCellSize);
				NewCell.mFilePath = Engine::FWorldPartitionManifest::MakeCellRelativePath(Desc.mOwnerCell);
				OutGrid.RegisterCell(NewCell);
				Cell = OutGrid.FindCellMutable(Desc.mOwnerCell);
			}

			Cell->mActorGuids.push_back(Desc.mActorGuid);
			Cell->mActorCount = static_cast<Uint32>(Cell->mActorGuids.size());

			if (Desc.mHasValidBounds) {
				// 소속 액터의 실제 바운드를 포함하도록 셀 콘텐츠 바운드를 확장
				Cell->mBounds.mMinimum.x = std::min(Cell->mBounds.mMinimum.x, Desc.mBounds.mMinimum.x);
				Cell->mBounds.mMinimum.y = std::min(Cell->mBounds.mMinimum.y, Desc.mBounds.mMinimum.y);
				Cell->mBounds.mMinimum.z = std::min(Cell->mBounds.mMinimum.z, Desc.mBounds.mMinimum.z);
				Cell->mBounds.mMaximum.x = std::max(Cell->mBounds.mMaximum.x, Desc.mBounds.mMaximum.x);
				Cell->mBounds.mMaximum.y = std::max(Cell->mBounds.mMaximum.y, Desc.mBounds.mMaximum.y);
				Cell->mBounds.mMaximum.z = std::max(Cell->mBounds.mMaximum.z, Desc.mBounds.mMaximum.z);
			}
		}

		// 여러 셀에 걸친 액터는 셀 간 의존성 사슬 대신 위에서 확장한 셀 콘텐츠 바운드 거리 판정으로 처리
		(void)OverlapCellsByActor;

		return true;
	}

	Engine::EWorldPartitionBuildStatus FWorldPartitionBuilder::EvaluateBuildStatus(const Editor::FEditorContext& Context, Engine::FWorldPartitionManifest* OutManifest) {
		const Engine::UWorld* World{Context.GetWorld()};
		const Engine::UWorldSettings* WorldSettings{World != nullptr ? World->GetWorldSettings() : nullptr};

		if (WorldSettings == nullptr || !WorldSettings->IsWorldPartitionEnabled()) {
			return Engine::EWorldPartitionBuildStatus::Disabled;
		}

		const std::filesystem::path& ScenePath{Context.GetScenePath()};

		if (ScenePath.empty()) {
			return Engine::EWorldPartitionBuildStatus::NotBuilt;
		}

		const std::filesystem::path ManifestPath{Engine::FWorldPartitionManifest::GetManifestPath(ScenePath)};
		std::error_code Code{};

		if (ManifestPath.empty() || !std::filesystem::is_regular_file(ManifestPath, Code)) {
			return Engine::EWorldPartitionBuildStatus::NotBuilt;
		}

		Engine::FWorldPartitionManifest Loaded{};
		Core::FString Error{};

		if (!Loaded.LoadFromFile(ManifestPath, Error)) {
			return Engine::EWorldPartitionBuildStatus::Failed;
		}

		if (OutManifest != nullptr) {
			*OutManifest = Loaded;
		}

		const std::filesystem::path PersistentPath{ManifestPath.parent_path() / Core::FilePath::FromUtf8(Loaded.mPersistentScenePath)};

		if (!std::filesystem::is_regular_file(PersistentPath, Code)) {
			return Engine::EWorldPartitionBuildStatus::NotBuilt;
		}

		if (Context.HasUnsavedSceneEdits()) {
			return Engine::EWorldPartitionBuildStatus::Dirty;
		}

		const Engine::FWorldPartitionSettings CurrentSettings{WorldSettings->GetWorldPartitionSettings()};

		if (!(Loaded.mSettings == CurrentSettings)) {
			return Engine::EWorldPartitionBuildStatus::Dirty;
		}

		const Uint64 ExpectedSignature{Engine::FWorldPartitionManifest::ComputeSourceSignature(ScenePath, CurrentSettings)};

		if (Loaded.mSourceContentHash != ExpectedSignature) {
			return Engine::EWorldPartitionBuildStatus::Dirty;
		}

		for (const Engine::FWorldPartitionCellDesc& Cell : Loaded.mCells) {
			const std::filesystem::path CellPath{ManifestPath.parent_path() / Core::FilePath::FromUtf8(Cell.mFilePath)};

			if (!std::filesystem::is_regular_file(CellPath, Code)) {
				return Engine::EWorldPartitionBuildStatus::Dirty;
			}
		}

		return Engine::EWorldPartitionBuildStatus::Ready;
	}

	bool FWorldPartitionBuilder::BuildPartition(const Engine::FWorldContext& EditorContext, const std::filesystem::path& SourceScenePath, const Engine::FWorldPartitionSettings& Settings, Editor::FWorldPartitionBuildReport& OutReport) {
		OutReport = {};
		const std::chrono::steady_clock::time_point StartTime{std::chrono::steady_clock::now()};

		const Engine::UWorld* EditorWorld{EditorContext.GetWorld()};

		if (EditorWorld == nullptr || EditorWorld->GetPersistentLevel() == nullptr) {
			OutReport.mError = "Editor world is invalid";

			return false;
		}

		if (!Settings.mEnabled) {
			OutReport.mError = "World Partition is disabled in World Settings";

			return false;
		}

		if (Settings.mCellSize < 4.0f || Settings.mActivationRange > Settings.mLoadRange || Settings.mLoadRange >= Settings.mUnloadRange) {
			OutReport.mError = "Invalid World Partition grid or streaming range settings";

			return false;
		}

		std::error_code Code{};

		if (SourceScenePath.empty() || !std::filesystem::is_regular_file(SourceScenePath, Code)) {
			OutReport.mError = "Save the source scene before building World Partition";

			return false;
		}

		Core::TArray<Engine::FWorldPartitionActorDesc> Descriptors{};
		Engine::FWorldPartitionGrid Grid{};

		if (!AnalyzeActors(*EditorWorld, Settings, Descriptors, Grid, OutReport.mWarnings)) {
			OutReport.mError = "Failed to analyze scene actors";

			return false;
		}

		Core::TMap<Core::FGuid, Engine::AActor*, Core::FGuidHash> ActorByGuid{};

		for (const auto& ActorPtr : EditorWorld->GetPersistentLevel()->GetActors()) {
			if (ActorPtr != nullptr && !ActorPtr->IsPendingDestroy()) {
				ActorByGuid[ActorPtr->GetGuid()] = ActorPtr.get();
			}
		}

		Core::TArray<Engine::AActor*> PersistentActors{};
		Core::TMap<Engine::FCellIndex, Core::TArray<Engine::AActor*>, Engine::FCellIndexHash> CellActors{};
		std::unordered_set<Core::FGuid, Core::FGuidHash> PersistentGuids{};
		std::unordered_set<Core::FGuid, Core::FGuidHash> SpatialGuids{};

		for (const Engine::FWorldPartitionActorDesc& Desc : Descriptors) {
			const Core::TMap<Core::FGuid, Engine::AActor*, Core::FGuidHash>::const_iterator Found{ActorByGuid.find(Desc.mActorGuid)};

			if (Found == ActorByGuid.end() || Found->second == nullptr) {
				continue;
			}

			if (!Desc.mIsSpatiallyLoaded) {
				PersistentActors.push_back(Found->second);
				PersistentGuids.insert(Desc.mActorGuid);
			} else {
				CellActors[Desc.mOwnerCell].push_back(Found->second);
				SpatialGuids.insert(Desc.mActorGuid);
			}
		}

		// 영속 액터와 공간 액터 간 중복 또는 누락을 선검증
		for (const Core::FGuid& Guid : SpatialGuids) {
			if (PersistentGuids.contains(Guid)) {
				OutReport.mError = "Validation failed: actor duplicated between Persistent and Spatial sets";

				return false;
			}
		}

		if (PersistentActors.size() + SpatialGuids.size() != Descriptors.size()) {
			OutReport.mError = "Validation failed: source actor count mismatch";

			return false;
		}

		const std::filesystem::path FinalDir{Engine::FWorldPartitionManifest::GetGeneratedDirectory(SourceScenePath)};
		const std::filesystem::path TempDir{FinalDir.parent_path() / (FinalDir.filename().wstring() + L".tmp")};
		const std::filesystem::path BackupDir{FinalDir.parent_path() / (FinalDir.filename().wstring() + L".bak")};

		std::filesystem::remove_all(TempDir, Code);
		std::filesystem::create_directories(TempDir / "Cells", Code);

		if (Code) {
			OutReport.mError = "Cannot create temporary World Partition staging directory";

			return false;
		}

		const std::filesystem::path TempPersistentPath{TempDir / "Persistent.scene"};

		if (!Engine::FCellSerializer::SavePersistentScene(TempPersistentPath, &EditorContext, PersistentActors, OutReport.mError)) {
			std::filesystem::remove_all(TempDir, Code);

			return false;
		}

		Engine::FWorldPartitionManifest Manifest{};
		Manifest.mVersion = Engine::FWorldPartitionManifest::CurrentVersion;
		Manifest.mSourceScene = Core::FilePath::ToGenericUtf8(SourceScenePath.filename());
		Manifest.mSourceContentHash = Engine::FWorldPartitionManifest::ComputeSourceSignature(SourceScenePath, Settings);
		Manifest.mBuildId = MakeBuildId(Manifest.mSourceContentHash);
		Manifest.mPersistentScenePath = "Persistent.scene";
		Manifest.mSettings = Settings;
		Manifest.mSourceActorCount = static_cast<Uint32>(Descriptors.size());
		Manifest.mPersistentActorCount = static_cast<Uint32>(PersistentActors.size());
		Manifest.mSpatialActorCount = static_cast<Uint32>(SpatialGuids.size());

		Core::TArray<Engine::FCellIndex> SortedCells{};
		SortedCells.reserve(Grid.GetCells().size());

		for (const auto& Entry : Grid.GetCells()) {
			SortedCells.push_back(Entry.first);
		}

		std::sort(SortedCells.begin(), SortedCells.end(), [](const Engine::FCellIndex& Left, const Engine::FCellIndex& Right) {
			return Left.Y != Right.Y ? Left.Y < Right.Y : Left.X < Right.X;
		});

		for (const Engine::FCellIndex& Index : SortedCells) {
			const Core::TMap<Engine::FCellIndex, Core::TArray<Engine::AActor*>, Engine::FCellIndexHash>::const_iterator ActorsIt{CellActors.find(Index)};

			if (ActorsIt == CellActors.end() || ActorsIt->second.empty()) {
				continue;
			}

			const Engine::FWorldPartitionCellDesc* Desc{Grid.FindCell(Index)};

			if (Desc == nullptr) {
				continue;
			}

			const std::filesystem::path CellPath{TempDir / Core::FilePath::FromUtf8(Desc->mFilePath)};

			if (!Engine::FCellSerializer::SaveCell(CellPath, Index, ActorsIt->second, OutReport.mError)) {
				std::filesystem::remove_all(TempDir, Code);

				return false;
			}

			Manifest.mCells.push_back(*Desc);

			for (const Core::FGuid& Guid : Desc->mActorGuids) {
				Manifest.mActorCellMap[Guid] = Index;
			}
		}

		const std::filesystem::path TempManifestPath{TempDir / "Partition.manifest"};

		if (!Manifest.SaveToFile(TempManifestPath, OutReport.mError)) {
			std::filesystem::remove_all(TempDir, Code);

			return false;
		}

		// 임시 디렉터리에서 Manifest 재로드와 모든 생성 파일 존재 여부를 검증
		Engine::FWorldPartitionManifest VerifiedManifest{};

		if (!VerifiedManifest.LoadFromFile(TempManifestPath, OutReport.mError) || !std::filesystem::is_regular_file(TempPersistentPath, Code)) {
			if (OutReport.mError.empty()) {
				OutReport.mError = "Validation failed while reloading generated manifest";
			}

			std::filesystem::remove_all(TempDir, Code);

			return false;
		}

		std::unordered_set<Core::FGuid, Core::FGuidHash> VerifiedCellGuids{};

		for (const Engine::FWorldPartitionCellDesc& Cell : VerifiedManifest.mCells) {
			const std::filesystem::path CellPath{TempDir / Core::FilePath::FromUtf8(Cell.mFilePath)};

			if (!std::filesystem::is_regular_file(CellPath, Code)) {
				OutReport.mError = "Validation failed: missing generated cell file " + Cell.mFilePath;
				std::filesystem::remove_all(TempDir, Code);

				return false;
			}

			for (const Core::FGuid& Guid : Cell.mActorGuids) {
				if (!VerifiedCellGuids.insert(Guid).second) {
					OutReport.mError = "Validation failed: duplicate actor GUID across cells";
					std::filesystem::remove_all(TempDir, Code);

					return false;
				}
			}
		}

		// 검증 성공 후 기존 정상 빌드 결과를 보호하며 디렉터리를 교체
		std::filesystem::remove_all(BackupDir, Code);
		const bool HadExisting{std::filesystem::exists(FinalDir, Code)};

		if (HadExisting) {
			std::filesystem::rename(FinalDir, BackupDir, Code);

			if (Code) {
				OutReport.mError = "Cannot replace existing World Partition output directory";
				std::filesystem::remove_all(TempDir, Code);

				return false;
			}
		}

		std::filesystem::rename(TempDir, FinalDir, Code);

		if (Code) {
			if (HadExisting) {
				std::error_code RestoreCode{};
				std::filesystem::rename(BackupDir, FinalDir, RestoreCode);
			}

			std::filesystem::remove_all(TempDir, Code);
			OutReport.mError = "Failed to finalize World Partition output directory";

			return false;
		}

		if (HadExisting) {
			std::filesystem::remove_all(BackupDir, Code);
		}

		OutReport.mSucceeded = true;
		OutReport.mSourceActorCount = Manifest.mSourceActorCount;
		OutReport.mPersistentActorCount = Manifest.mPersistentActorCount;
		OutReport.mSpatialActorCount = Manifest.mSpatialActorCount;
		OutReport.mGeneratedCellCount = static_cast<Uint32>(Manifest.mCells.size());
		OutReport.mGeneratedFileBytes = ComputeDirectoryBytes(FinalDir);
		OutReport.mBuildTimeSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - StartTime).count();
		OutReport.mBuildId = Manifest.mBuildId;
		OutReport.mOutputDirectory = Core::FilePath::ToGenericUtf8(FinalDir);

		MACAW_LOG(LogWorldPartitionBuilder, Log,
			"[WorldPartitionBuilder] Source={} Persistent={} Spatial={} Cells={} Bytes={} Time={:.3f}s Warnings={}",
			OutReport.mSourceActorCount, OutReport.mPersistentActorCount, OutReport.mSpatialActorCount,
			OutReport.mGeneratedCellCount, OutReport.mGeneratedFileBytes, OutReport.mBuildTimeSeconds, OutReport.mWarnings.size());

		return true;
	}

	void FWorldPartitionEditorCache::InvalidateBuildStatus() {
		mBuildValid = false;
		mLastFileCheck = {};
	}

	void FWorldPartitionEditorCache::RefreshFileStamp(const std::filesystem::path& ScenePath) {
		const auto Now{std::chrono::steady_clock::now()};
		if (mLastFileCheck != std::chrono::steady_clock::time_point{} && Now - mLastFileCheck < std::chrono::milliseconds{500}) {
			return;
		}
		mLastFileCheck = Now;

		const auto WriteTime{[](const std::filesystem::path& Path) {
			std::error_code Error{};
			return Path.empty() ? std::filesystem::file_time_type{} : std::filesystem::last_write_time(Path, Error);
		}};
		const std::filesystem::path ManifestPath{Engine::FWorldPartitionManifest::GetManifestPath(ScenePath)};
		const std::filesystem::path GeneratedPath{Engine::FWorldPartitionManifest::GetGeneratedDirectory(ScenePath)};
		const auto SceneTime{WriteTime(ScenePath)};
		const auto ManifestTime{WriteTime(ManifestPath)};
		const auto GeneratedTime{WriteTime(GeneratedPath)};
		const auto CellsTime{WriteTime(GeneratedPath.empty() ? std::filesystem::path{} : GeneratedPath / "Cells")};
		if (SceneTime != mSceneWriteTime || ManifestTime != mManifestWriteTime || GeneratedTime != mGeneratedWriteTime || CellsTime != mCellsWriteTime) {
			mBuildValid = false;
			mSceneWriteTime = SceneTime;
			mManifestWriteTime = ManifestTime;
			mGeneratedWriteTime = GeneratedTime;
			mCellsWriteTime = CellsTime;
		}
	}

	const FWorldPartitionEditorCache::FBuildSnapshot& FWorldPartitionEditorCache::GetBuildSnapshot(const FEditorContext& Context) {
		const Engine::UWorld* World{Context.GetWorld()};
		const Engine::UWorldSettings* WorldSettings{World != nullptr ? World->GetWorldSettings() : nullptr};
		const Engine::FWorldPartitionSettings Settings{WorldSettings != nullptr ? WorldSettings->GetWorldPartitionSettings() : Engine::FWorldPartitionSettings{}};
		const std::filesystem::path& ScenePath{Context.GetScenePath()};
		if (mBuildPath != ScenePath) {
			mLastFileCheck = {};
		}
		RefreshFileStamp(ScenePath);

		const Uint64 Revision{Context.GetSceneRevision()};
		const bool UnsavedEdits{Context.HasUnsavedSceneEdits()};
		if (!mBuildValid || mBuildWorld != World || mBuildPath != ScenePath || mBuildRevision != Revision || !(mBuildSettings == Settings) || mBuildUnsavedEdits != UnsavedEdits) {
			mBuild.mManifest = {};
			mBuild.mStatus = FWorldPartitionBuilder::EvaluateBuildStatus(Context, &mBuild.mManifest);
			mBuildWorld = World;
			mBuildPath = ScenePath;
			mBuildRevision = Revision;
			mBuildSettings = Settings;
			mBuildUnsavedEdits = UnsavedEdits;
			mBuildValid = true;
		}
		return mBuild;
	}

	const FWorldPartitionEditorCache::FGridSnapshot& FWorldPartitionEditorCache::GetGridSnapshot(const FEditorContext& Context) {
		const Engine::UWorld* World{Context.GetWorld()};
		const Engine::UWorldSettings* WorldSettings{World != nullptr ? World->GetWorldSettings() : nullptr};
		const Engine::FWorldPartitionSettings Settings{WorldSettings != nullptr ? WorldSettings->GetWorldPartitionSettings() : Engine::FWorldPartitionSettings{}};
		const Uint64 Revision{Context.GetSceneRevision()};
		if (!mGridValid || mGridWorld != World || mGridRevision != Revision || !(mGridSettings == Settings) || Context.IsSceneEditActive()) {
			mGrid = {};
			if (World != nullptr && WorldSettings != nullptr) {
				FWorldPartitionBuilder::AnalyzeActors(*World, Settings, mGrid.mDescriptors, mGrid.mGrid, mGrid.mWarnings);
			}
			mGridWorld = World;
			mGridRevision = Revision;
			mGridSettings = Settings;
			mGridValid = !Context.IsSceneEditActive();
		}
		return mGrid;
	}

}
