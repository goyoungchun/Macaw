#include "Engine/WorldPartition/FWorldPartitionManifest.h"
#include "Engine/WorldPartition/FWorldPartitionGrid.h"
#include "Asset/FAssetFile.h"
#include "Core/FAtomicFileWriter.h"
#include "Core/FilePath.h"
#include "Serialization/JsonArchive.h"

#include <cstring>
#include <fstream>

namespace Engine {

	namespace {

		Uint64 HashBytes(Uint64 Seed, const void* Data, std::size_t Size) {
			const Uint8* Bytes{static_cast<const Uint8*>(Data)};
			Uint64 Hash{Seed};

			for (std::size_t Index{}; Index < Size; ++Index) {
				Hash ^= static_cast<Uint64>(Bytes[Index]);
				Hash *= 1099511628211ull;
			}

			return Hash;
		}

		void SerializeVector3(Core::FArchive& Archive, const Core::FString& Name, FVector& Value) {
			if (Archive.BeginObject(Name)) {
				Archive.Serialize("X", Value.x);
				Archive.Serialize("Y", Value.y);
				Archive.Serialize("Z", Value.z);
				Archive.EndObject();
			}
		}

		void SerializeBox(Core::FArchive& Archive, const Core::FString& Name, FBox& Box) {
			if (Archive.BeginObject(Name)) {
				SerializeVector3(Archive, "Min", Box.mMinimum);
				SerializeVector3(Archive, "Max", Box.mMaximum);
				Archive.EndObject();
			}
		}

	}

	std::filesystem::path FWorldPartitionManifest::GetGeneratedDirectory(const std::filesystem::path& SourceScenePath) {
		if (SourceScenePath.empty()) {
			return {};
		}

		return SourceScenePath.parent_path() / "Generated" / SourceScenePath.stem();
	}

	std::filesystem::path FWorldPartitionManifest::GetManifestPath(const std::filesystem::path& SourceScenePath) {
		const std::filesystem::path GeneratedDir{GetGeneratedDirectory(SourceScenePath)};

		return GeneratedDir.empty() ? std::filesystem::path{} : (GeneratedDir / "Partition.manifest");
	}

	std::filesystem::path FWorldPartitionManifest::GetPersistentScenePath(const std::filesystem::path& SourceScenePath) {
		const std::filesystem::path GeneratedDir{GetGeneratedDirectory(SourceScenePath)};

		return GeneratedDir.empty() ? std::filesystem::path{} : (GeneratedDir / "Persistent.scene");
	}

	Core::FString FWorldPartitionManifest::MakeCellRelativePath(const Engine::FCellIndex& Index) {
		return "Cells/Cell_" + std::to_string(Index.X) + "_" + std::to_string(Index.Y) + ".cell";
	}

	Uint64 FWorldPartitionManifest::ComputeSourceSignature(const std::filesystem::path& SourceScenePath, const Engine::FWorldPartitionSettings& Settings) {
		Uint64 Hash{14695981039346656037ull};

		if (!SourceScenePath.empty()) {
			Core::TArray<Uint8> Payload{};
			Core::FString LoadError{};

			// 에디터 카메라 변경이나 썸네일 저장만으로 빌드가 무효화되지 않도록 월드 본문만 해싱
			if (Asset::FAssetFile::Load(SourceScenePath, Asset::EAssetType::Scene, Payload, LoadError)) {
				const Core::FString Text{reinterpret_cast<const char*>(Payload.data()), Payload.size()};
				const std::size_t CameraPos{Text.find("\"PerspectiveCamera\"")};
				const std::size_t HashLength{CameraPos != Core::FString::npos ? CameraPos : Text.size()};
				Hash = HashBytes(Hash, Text.data(), HashLength);
			} else {
				std::ifstream File{SourceScenePath, std::ios::binary};

				if (File.is_open()) {
					char Buffer[4096]{};

					while (File.good()) {
						File.read(Buffer, sizeof(Buffer));
						const std::streamsize ReadCount{File.gcount()};

						if (ReadCount > 0) {
							Hash = HashBytes(Hash, Buffer, static_cast<std::size_t>(ReadCount));
						}
					}
				}
			}
		}

		Hash = HashBytes(Hash, &Settings.mEnabled, sizeof(Settings.mEnabled));
		Hash = HashBytes(Hash, &Settings.mGridOrigin, sizeof(Settings.mGridOrigin));
		Hash = HashBytes(Hash, &Settings.mCellSize, sizeof(Settings.mCellSize));
		Hash = HashBytes(Hash, &Settings.mActivationRange, sizeof(Settings.mActivationRange));
		Hash = HashBytes(Hash, &Settings.mLoadRange, sizeof(Settings.mLoadRange));
		Hash = HashBytes(Hash, &Settings.mUnloadRange, sizeof(Settings.mUnloadRange));
		Hash = HashBytes(Hash, &Settings.mStreamingBudgetMs, sizeof(Settings.mStreamingBudgetMs));
		Hash = HashBytes(Hash, &Settings.mMaxConcurrentLoadJobs, sizeof(Settings.mMaxConcurrentLoadJobs));

		return Hash;
	}

	bool FWorldPartitionManifest::SaveToFile(const std::filesystem::path& Path, Core::FString& OutError) const {
		OutError.clear();

		Serialization::FJsonArchive Archive{Core::EArchiveMode::Saving};
		Uint32 Version{mVersion};
		Core::FString SourceScene{mSourceScene};
		Core::FString BuildId{mBuildId};
		Core::FString SourceHashText{std::to_string(mSourceContentHash)};
		Core::FString PersistentPath{mPersistentScenePath};
		Engine::FWorldPartitionSettings Settings{mSettings};
		Uint32 SourceActorCount{mSourceActorCount};
		Uint32 PersistentActorCount{mPersistentActorCount};
		Uint32 SpatialActorCount{mSpatialActorCount};

		Archive.Serialize("Version", Version);
		Archive.Serialize("SourceScene", SourceScene);
		Archive.Serialize("BuildId", BuildId);
		Archive.Serialize("SourceContentHash", SourceHashText);
		Archive.Serialize("PersistentScene", PersistentPath);
		Archive.Serialize("SourceActorCount", SourceActorCount);
		Archive.Serialize("PersistentActorCount", PersistentActorCount);
		Archive.Serialize("SpatialActorCount", SpatialActorCount);

		if (Archive.BeginObject("Settings")) {
			Archive.Serialize("Enabled", Settings.mEnabled);
			SerializeVector3(Archive, "GridOrigin", Settings.mGridOrigin);
			Archive.Serialize("CellSize", Settings.mCellSize);
			Archive.Serialize("ActivationRange", Settings.mActivationRange);
			Archive.Serialize("LoadRange", Settings.mLoadRange);
			Archive.Serialize("UnloadRange", Settings.mUnloadRange);
			Archive.Serialize("StreamingBudgetMs", Settings.mStreamingBudgetMs);
			Archive.Serialize("MaxConcurrentLoadJobs", Settings.mMaxConcurrentLoadJobs);
			Archive.EndObject();
		}

		Uint32 CellCount{static_cast<Uint32>(mCells.size())};

		if (Archive.BeginArray("Cells", CellCount)) {
			for (Uint32 Index{}; Index < CellCount && !Archive.HasError(); ++Index) {
				if (!Archive.BeginObject(std::to_string(Index))) {
					break;
				}

				Engine::FWorldPartitionCellDesc Cell{mCells[Index]};
				Archive.Serialize("X", Cell.mIndex.X);
				Archive.Serialize("Y", Cell.mIndex.Y);
				Archive.Serialize("ActorCount", Cell.mActorCount);
				Archive.Serialize("FilePath", Cell.mFilePath);
				SerializeBox(Archive, "Bounds", Cell.mBounds);

				Uint32 GuidCount{static_cast<Uint32>(Cell.mActorGuids.size())};

				if (Archive.BeginArray("ActorGuids", GuidCount)) {
					for (Uint32 GuidIndex{}; GuidIndex < GuidCount; ++GuidIndex) {
						Core::FString GuidText{Cell.mActorGuids[GuidIndex].ToString()};
						Archive.Serialize(std::to_string(GuidIndex), GuidText);
					}

					Archive.EndArray();
				}

				Uint32 DepCount{static_cast<Uint32>(Cell.mDependencies.size())};

				if (Archive.BeginArray("Dependencies", DepCount)) {
					for (Uint32 DepIndex{}; DepIndex < DepCount; ++DepIndex) {
						if (Archive.BeginObject(std::to_string(DepIndex))) {
							Engine::FCellIndex Dep{Cell.mDependencies[DepIndex]};
							Archive.Serialize("X", Dep.X);
							Archive.Serialize("Y", Dep.Y);
							Archive.EndObject();
						}
					}

					Archive.EndArray();
				}

				Archive.EndObject();
			}

			Archive.EndArray();
		}

		if (Archive.HasError()) {
			OutError = Archive.GetError();

			return false;
		}

		const Core::FString Payload{Archive.ToString()};
		Core::FAtomicFileWriter Writer{};

		if (!Writer.Open(Path, OutError)) {
			return false;
		}

		Writer.GetStream().write(Payload.data(), static_cast<std::streamsize>(Payload.size()));

		return Writer.Commit(OutError);
	}

	bool FWorldPartitionManifest::LoadFromFile(const std::filesystem::path& Path, Core::FString& OutError) {
		OutError.clear();
		*this = {};

		std::ifstream File{Path, std::ios::binary};

		if (!File.is_open()) {
			OutError = "Cannot open world partition manifest";

			return false;
		}

		const Core::FString Content{std::istreambuf_iterator<char>{File}, std::istreambuf_iterator<char>{}};
		Serialization::FJsonArchive Archive{Core::EArchiveMode::Loading};

		if (!Archive.Parse(Content)) {
			OutError = Archive.GetError();

			return false;
		}

		Archive.Serialize("Version", mVersion);

		if (Archive.HasError() || mVersion != CurrentVersion) {
			OutError = Archive.HasError() ? Archive.GetError() : "Unsupported world partition manifest version";

			return false;
		}

		Core::FString SourceHashText{};
		Archive.Serialize("SourceScene", mSourceScene);
		Archive.Serialize("BuildId", mBuildId);

		if (Archive.HasField("SourceContentHash")) {
			Archive.Serialize("SourceContentHash", SourceHashText);
		}

		if (Archive.HasField("PersistentScene")) {
			Archive.Serialize("PersistentScene", mPersistentScenePath);
		}

		if (Archive.HasField("SourceActorCount")) {
			Archive.Serialize("SourceActorCount", mSourceActorCount);
		}

		if (Archive.HasField("PersistentActorCount")) {
			Archive.Serialize("PersistentActorCount", mPersistentActorCount);
		}

		if (Archive.HasField("SpatialActorCount")) {
			Archive.Serialize("SpatialActorCount", mSpatialActorCount);
		}

		if (!SourceHashText.empty()) {
			try {
				mSourceContentHash = std::stoull(SourceHashText);
			} catch (...) {
				mSourceContentHash = 0ull;
			}
		}

		if (Archive.HasField("Settings") && Archive.BeginObject("Settings")) {
			Archive.Serialize("Enabled", mSettings.mEnabled);
			SerializeVector3(Archive, "GridOrigin", mSettings.mGridOrigin);
			Archive.Serialize("CellSize", mSettings.mCellSize);
			Archive.Serialize("ActivationRange", mSettings.mActivationRange);
			Archive.Serialize("LoadRange", mSettings.mLoadRange);
			Archive.Serialize("UnloadRange", mSettings.mUnloadRange);
			Archive.Serialize("StreamingBudgetMs", mSettings.mStreamingBudgetMs);
			Archive.Serialize("MaxConcurrentLoadJobs", mSettings.mMaxConcurrentLoadJobs);
			Archive.EndObject();
		}

		Uint32 CellCount{};

		if (Archive.HasField("Cells") && Archive.BeginArray("Cells", CellCount)) {
			mCells.reserve(CellCount);

			for (Uint32 Index{}; Index < CellCount && !Archive.HasError(); ++Index) {
				if (!Archive.BeginObject(std::to_string(Index))) {
					break;
				}

				Engine::FWorldPartitionCellDesc Cell{};
				Archive.Serialize("X", Cell.mIndex.X);
				Archive.Serialize("Y", Cell.mIndex.Y);
				Archive.Serialize("ActorCount", Cell.mActorCount);
				Archive.Serialize("FilePath", Cell.mFilePath);

				if (Archive.HasField("Bounds")) {
					SerializeBox(Archive, "Bounds", Cell.mBounds);
				} else {
					Cell.mBounds = FWorldPartitionGrid::ComputeCellBounds(Cell.mIndex, mSettings.mGridOrigin, mSettings.mCellSize);
				}

				Uint32 GuidCount{};

				if (Archive.HasField("ActorGuids") && Archive.BeginArray("ActorGuids", GuidCount)) {
					Cell.mActorGuids.reserve(GuidCount);

					for (Uint32 GuidIndex{}; GuidIndex < GuidCount; ++GuidIndex) {
						Core::FString GuidText{};
						Archive.Serialize(std::to_string(GuidIndex), GuidText);
						Core::FGuid Parsed{};

						if (Core::FGuid::Parse(GuidText, Parsed)) {
							Cell.mActorGuids.push_back(Parsed);
							mActorCellMap[Parsed] = Cell.mIndex;
						}
					}

					Archive.EndArray();
				}

				Uint32 DepCount{};

				if (Archive.HasField("Dependencies") && Archive.BeginArray("Dependencies", DepCount)) {
					Cell.mDependencies.reserve(DepCount);

					for (Uint32 DepIndex{}; DepIndex < DepCount; ++DepIndex) {
						if (Archive.BeginObject(std::to_string(DepIndex))) {
							Engine::FCellIndex Dep{};
							Archive.Serialize("X", Dep.X);
							Archive.Serialize("Y", Dep.Y);
							Cell.mDependencies.push_back(Dep);
							Archive.EndObject();
						}
					}

					Archive.EndArray();
				}

				Archive.EndObject();
				mCells.push_back(std::move(Cell));
			}

			Archive.EndArray();
		}

		if (Archive.HasError()) {
			OutError = Archive.GetError();

			return false;
		}

		return true;
	}

}
