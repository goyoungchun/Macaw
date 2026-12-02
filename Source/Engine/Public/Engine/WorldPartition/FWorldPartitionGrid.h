#pragma once

#include "Engine/WorldPartition/FWorldPartitionTypes.h"

namespace Engine {

	// 평면 균일 격자와 공간 해시 기반 희소 셀 검색기
	class FWorldPartitionGrid {
	public:
		// 월드 좌표를 격자 셀 좌표로 변환
		static Engine::FCellIndex ComputeCellIndex(const FVector& Position, const FVector& Origin, float CellSize);

		// 셀 좌표에 대응하는 월드 공간 경계 상자를 계산
		static FBox ComputeCellBounds(const Engine::FCellIndex& Index, const FVector& Origin, float CellSize, float MinZ = -10000.0f, float MaxZ = 10000.0f);

		// 기준 위치에서 경계 상자까지의 평면 최단 거리 제곱을 계산
		static float ComputeDistanceSquaredXY(const FVector& Point, const FBox& Bounds);

	public:
		void Configure(const FVector& Origin, float CellSize);
		void Clear();

		const FVector& GetOrigin() const;
		float GetCellSize() const;

		bool RegisterCell(const Engine::FWorldPartitionCellDesc& Desc);
		const Engine::FWorldPartitionCellDesc* FindCell(const Engine::FCellIndex& Index) const;
		Engine::FWorldPartitionCellDesc* FindCellMutable(const Engine::FCellIndex& Index);

		// 경계 상자와 겹치는 등록 셀 목록을 해시 조회로 반환
		Core::TArray<Engine::FCellIndex> QueryCellsInBoxXY(const FBox& Bounds) const;

		// 반경 이내에 겹치는 등록 셀 목록을 해시 조회로 반환
		Core::TArray<Engine::FCellIndex> QueryCellsInRadiusXY(const FVector& Center, float Radius) const;

		// 경계 상자와 겹치는 모든 이론상 셀 좌표를 반환
		Core::TArray<Engine::FCellIndex> GetOverlappingCellIndices(const FBox& Bounds) const;

		const Core::TMap<Engine::FCellIndex, Engine::FWorldPartitionCellDesc, Engine::FCellIndexHash>& GetCells() const;

	private:
		FVector mOrigin{};
		float mCellSize{128.0f};
		// 셀 콘텐츠 바운드가 기본 격자 칸을 넘어선 최대 평면 여유 거리
		float mMaxBoundsPadding{0.0f};
		Core::TMap<Engine::FCellIndex, Engine::FWorldPartitionCellDesc, Engine::FCellIndexHash> mCells{};
	};

}
