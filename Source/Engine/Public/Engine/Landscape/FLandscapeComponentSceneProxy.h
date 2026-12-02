/**
 * @file
 * @brief 지형 전용 정점 처리에 필요한 격자와 높이맵을 보관하는 씬 프록시를 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"
#include "Engine/FPrimitiveSceneProxy.h"
#include "Engine/Landscape/FLandscapeHeightmapRegion.h"
#include "Engine/Landscape/FLandscapeWeightmapData.h"

#include <memory>
#include <span>

namespace Asset {
    class UTexture2D;
}

namespace Engine {
    /**
     * @brief 타일 해상도에 맞는 평면 격자 메시를 생성하거나 재사용합니다.
     * @param[in] Quads 한 변의 쿼드 수입니다. 1~1024 범위를 지원합니다.
     * @param[in] SetTessFlag 홀이 있는 쿼드에 사용할 PhysX 대각선 방향입니다.
     * @param[in] QuadHoleMasks 행 우선 순서로 배치한 쿼드별 홀 비트입니다.
     * @return 격자 메시의 공유 소유권입니다. 그릴 면이 없거나 메시 생성에 실패하면 빈 포인터입니다.
     */
    std::shared_ptr<Asset::UStaticMesh> AcquireLandscapeGrid(Uint32 Quads, bool SetTessFlag = true, std::span<const Uint8> QuadHoleMasks = {});

    /** @brief 셰이더로 홀을 잘라낼 수 있도록 두 면을 유지하면서 홀 쿼드의 대각선을 맞춥니다. */
    std::shared_ptr<Asset::UStaticMesh> CreateLandscapeSurfaceGrid(Uint32 Quads, std::span<const Uint8> QuadHoleMasks);

    struct FLandscapeGridLod {
        Uint32 mQuadsPerSide{};
        std::shared_ptr<Asset::UStaticMesh> mMesh{};
    };

    // 배열 인덱스가 LOD 번호입니다. 모든 메시가 같은 타일 크기를 덮습니다.
    using FLandscapeGridLods = Core::TArray<FLandscapeGridLod>;

    std::shared_ptr<const FLandscapeGridLods> AcquireLandscapeGridLods(Uint32 BaseQuads);

    struct FLandscapeTileLocation {
        Core::FGuid mLandscapeId{};
        Int32 mTileX{};
        Int32 mTileY{};
        Uint32 mBaseQuads{};
    };

    struct FLandscapeHoleMask {
        Core::TArray<Uint8> mQuadMasks{};
        Uint32 mQuadsPerSide{};
        bool mSetTessFlag{true};
    };

    /** @brief 타일의 렌더링에 필요한 격자와 높이맵 텍스처의 수명을 유지하는 씬 프록시입니다. */
    class FLandscapeComponentSceneProxy final : public Engine::FPrimitiveSceneProxy {
    public:
        /**
         * @brief 타일의 렌더 리소스와 높이 디코딩 설정을 보관합니다.
         * @param[in] Grid 정점과 인덱스를 제공하는 공유 평면 격자입니다.
         * @param[in] Heightmap 높이와 법선을 담은 공유 텍스처 페이지입니다.
         * @param[in] HeightmapOrigin 텍스처 안에서 타일의 시작 텍셀 좌표입니다.
         * @param[in] HeightEncoding 저장된 높이를 복원할 최소·최대 범위입니다.
         * @param[in] GridLods 타일 크기를 공유하는 LOD 메시 목록입니다.
         * @param[in] TileLocation 이웃 타일을 찾기 위한 루트 ID와 전체 지형 좌표입니다.
         * @param[in] HoleMask 픽셀 셰이더에 전달할 원본 해상도의 홀 마스크입니다.
         * @param[in] WeightmapData 타일의 가중치 텍스처와 머티리얼 레이어 배치입니다.
         */
        FLandscapeComponentSceneProxy(
            std::shared_ptr<Asset::UStaticMesh> Grid, std::shared_ptr<Asset::UTexture2D> Heightmap,
            const FVector2& HeightmapOrigin, const FLandscapeHeightEncoding& HeightEncoding,
            std::shared_ptr<const FLandscapeGridLods> GridLods, const FLandscapeTileLocation& TileLocation,
            FLandscapeHoleMask HoleMask, const FLandscapeWeightmapData& WeightmapData);

    public:
        /**
         * @brief 렌더러에 지형 전용 정점 처리를 지정합니다.
         * @return Landscape 정점 팩토리 유형입니다.
         */
        Engine::EVertexFactoryType GetVertexFactoryType() const override;
        /**
         * @brief 타일이 참조하는 높이맵 페이지를 조회합니다.
         * @return 프록시가 공유 소유하는 텍스처의 비소유 주소입니다.
         */
        Asset::UTexture2D* GetHeightmap() const;
        /**
         * @brief 높이맵 페이지 안에서 타일의 원점을 조회합니다.
         * @return 시작 텍셀의 XY 좌표입니다.
         */
        const FVector2& GetHeightmapOrigin() const;
        /**
         * @brief 정점 셰이더에서 높이를 복원하는 데 필요한 범위를 조회합니다.
         * @return 프록시가 보관하는 높이 인코딩의 참조입니다.
         */
        const Engine::FLandscapeHeightEncoding& GetHeightEncoding() const;
        const Engine::FLandscapeWeightmapData& GetWeightmapData() const;

        // nullptr이면 렌더러는 기존 기본 그리드를 사용합니다.
        const FLandscapeGridLods* GetGridLods() const { return mGridLods.get(); }
        const FLandscapeTileLocation& GetTileLocation() const { return mTileLocation; }
        const FLandscapeHoleMask& GetHoleMask() const { return mHoleMask; }

    private:
        std::shared_ptr<Asset::UStaticMesh> mGrid{}; ///< 렌더 중 사용되는 타일 평면 격자의 공유 소유권입니다.
        std::shared_ptr<Asset::UTexture2D> mHeightmap{}; ///< 렌더 중 사용되는 높이·법선 페이지의 공유 소유권입니다.
        FVector2 mHeightmapOrigin{}; ///< 텍스처 페이지 안의 타일 시작 텍셀 좌표입니다.
        Engine::FLandscapeHeightEncoding mHeightEncoding{}; ///< 셰이더가 높이를 복원할 때 사용하는 범위입니다.
        // 프록시가 공유 LOD 목록과 그 안의 메시를 참조하는 동안 수명을 유지합니다.
        std::shared_ptr<const FLandscapeGridLods> mGridLods{};
        FLandscapeTileLocation mTileLocation{};
        FLandscapeHoleMask mHoleMask{};
        Engine::FLandscapeWeightmapData mWeightmapData{}; ///< 프록시가 타일의 가중치 텍스처를 공유 소유합니다.
    };
}
