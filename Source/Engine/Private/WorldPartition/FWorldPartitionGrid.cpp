#include "Engine/WorldPartition/FWorldPartitionGrid.h"

#include <algorithm>
#include <cmath>

namespace Engine {

	Engine::FCellIndex FWorldPartitionGrid::ComputeCellIndex(const FVector& Position, const FVector& Origin, float CellSize) {
		const float SafeSize{std::isfinite(CellSize) && CellSize > 0.001f ? CellSize : 128.0f};

		return {
			static_cast<Int32>(std::floor((Position.x - Origin.x) / SafeSize)),
			static_cast<Int32>(std::floor((Position.y - Origin.y) / SafeSize))
		};
	}

	FBox FWorldPartitionGrid::ComputeCellBounds(const Engine::FCellIndex& Index, const FVector& Origin, float CellSize, float MinZ, float MaxZ) {
		const float SafeSize{std::isfinite(CellSize) && CellSize > 0.001f ? CellSize : 128.0f};
		const float MinX{Origin.x + static_cast<float>(Index.X) * SafeSize};
		const float MinY{Origin.y + static_cast<float>(Index.Y) * SafeSize};

		return FBox{
			FVector{MinX, MinY, MinZ},
			FVector{MinX + SafeSize, MinY + SafeSize, MaxZ}
		};
	}

	float FWorldPartitionGrid::ComputeDistanceSquaredXY(const FVector& Point, const FBox& Bounds) {
		const float ClosestX{std::clamp(Point.x, Bounds.mMinimum.x, Bounds.mMaximum.x)};
		const float ClosestY{std::clamp(Point.y, Bounds.mMinimum.y, Bounds.mMaximum.y)};
		const float DeltaX{Point.x - ClosestX};
		const float DeltaY{Point.y - ClosestY};

		return DeltaX * DeltaX + DeltaY * DeltaY;
	}

	void FWorldPartitionGrid::Configure(const FVector& Origin, float CellSize) {
		mOrigin = Origin;
		mCellSize = std::isfinite(CellSize) && CellSize >= 4.0f ? CellSize : 128.0f;
	}

	void FWorldPartitionGrid::Clear() {
		mCells.clear();
		mMaxBoundsPadding = 0.0f;
	}

	const FVector& FWorldPartitionGrid::GetOrigin() const {
		return mOrigin;
	}

	float FWorldPartitionGrid::GetCellSize() const {
		return mCellSize;
	}

	bool FWorldPartitionGrid::RegisterCell(const Engine::FWorldPartitionCellDesc& Desc) {
		const FBox Nominal{ComputeCellBounds(Desc.mIndex, mOrigin, mCellSize)};
		const float PadMinX{std::max(0.0f, Nominal.mMinimum.x - Desc.mBounds.mMinimum.x)};
		const float PadMaxX{std::max(0.0f, Desc.mBounds.mMaximum.x - Nominal.mMaximum.x)};
		const float PadMinY{std::max(0.0f, Nominal.mMinimum.y - Desc.mBounds.mMinimum.y)};
		const float PadMaxY{std::max(0.0f, Desc.mBounds.mMaximum.y - Nominal.mMaximum.y)};
		const float CellPad{std::max(std::max(PadMinX, PadMaxX), std::max(PadMinY, PadMaxY))};
		mMaxBoundsPadding = std::max(mMaxBoundsPadding, CellPad);
		mCells[Desc.mIndex] = Desc;

		return true;
	}

	const Engine::FWorldPartitionCellDesc* FWorldPartitionGrid::FindCell(const Engine::FCellIndex& Index) const {
		const Core::TMap<Engine::FCellIndex, Engine::FWorldPartitionCellDesc, Engine::FCellIndexHash>::const_iterator Found{mCells.find(Index)};

		return Found != mCells.end() ? &Found->second : nullptr;
	}

	Engine::FWorldPartitionCellDesc* FWorldPartitionGrid::FindCellMutable(const Engine::FCellIndex& Index) {
		const Core::TMap<Engine::FCellIndex, Engine::FWorldPartitionCellDesc, Engine::FCellIndexHash>::iterator Found{mCells.find(Index)};

		return Found != mCells.end() ? &Found->second : nullptr;
	}

	Core::TArray<Engine::FCellIndex> FWorldPartitionGrid::QueryCellsInBoxXY(const FBox& Bounds) const {
		Core::TArray<Engine::FCellIndex> Result{};

		if (mCells.empty()) {
			return Result;
		}

		const Engine::FCellIndex MinCell{ComputeCellIndex(Bounds.mMinimum, mOrigin, mCellSize)};
		const Engine::FCellIndex MaxCell{ComputeCellIndex(Bounds.mMaximum, mOrigin, mCellSize)};

		for (Int32 Y{MinCell.Y}; Y <= MaxCell.Y; ++Y) {
			for (Int32 X{MinCell.X}; X <= MaxCell.X; ++X) {
				const Engine::FCellIndex Index{X, Y};

				if (mCells.contains(Index)) {
					Result.push_back(Index);
				}
			}
		}

		return Result;
	}

	Core::TArray<Engine::FCellIndex> FWorldPartitionGrid::QueryCellsInRadiusXY(const FVector& Center, float Radius) const {
		Core::TArray<Engine::FCellIndex> Result{};

		if (mCells.empty() || !std::isfinite(Radius) || Radius < 0.0f) {
			return Result;
		}

		const float SearchRadius{Radius + mMaxBoundsPadding};
		const FBox QueryBox{
			FVector{Center.x - SearchRadius, Center.y - SearchRadius, Center.z},
			FVector{Center.x + SearchRadius, Center.y + SearchRadius, Center.z}
		};
		const Engine::FCellIndex MinCell{ComputeCellIndex(QueryBox.mMinimum, mOrigin, mCellSize)};
		const Engine::FCellIndex MaxCell{ComputeCellIndex(QueryBox.mMaximum, mOrigin, mCellSize)};
		const float RadiusSquared{Radius * Radius};

		for (Int32 Y{MinCell.Y}; Y <= MaxCell.Y; ++Y) {
			for (Int32 X{MinCell.X}; X <= MaxCell.X; ++X) {
				const Engine::FCellIndex Index{X, Y};
				const Engine::FWorldPartitionCellDesc* Cell{FindCell(Index)};

				if (Cell != nullptr && ComputeDistanceSquaredXY(Center, Cell->mBounds) <= RadiusSquared) {
					Result.push_back(Index);
				}
			}
		}

		return Result;
	}

	Core::TArray<Engine::FCellIndex> FWorldPartitionGrid::GetOverlappingCellIndices(const FBox& Bounds) const {
		Core::TArray<Engine::FCellIndex> Result{};
		// 격자 경계선에 정확히 닿는 경우 인접 셀로 오판하지 않도록 미세 여유를 차감
		const float BoundaryEpsilon{0.001f};
		const FVector AdjustedMax{
			std::max(Bounds.mMinimum.x, Bounds.mMaximum.x - BoundaryEpsilon),
			std::max(Bounds.mMinimum.y, Bounds.mMaximum.y - BoundaryEpsilon),
			Bounds.mMaximum.z
		};
		const Engine::FCellIndex MinCell{ComputeCellIndex(Bounds.mMinimum, mOrigin, mCellSize)};
		const Engine::FCellIndex MaxCell{ComputeCellIndex(AdjustedMax, mOrigin, mCellSize)};

		for (Int32 Y{MinCell.Y}; Y <= MaxCell.Y; ++Y) {
			for (Int32 X{MinCell.X}; X <= MaxCell.X; ++X) {
				Result.push_back({X, Y});
			}
		}

		return Result;
	}

	const Core::TMap<Engine::FCellIndex, Engine::FWorldPartitionCellDesc, Engine::FCellIndexHash>& FWorldPartitionGrid::GetCells() const {
		return mCells;
	}

}
