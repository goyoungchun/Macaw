#pragma once

#include "Engine/Landscape/FLandscapeWeightmapData.h"

namespace Asset {
    class FAssetManager;
}

namespace Engine {

    /** @brief 전체 지형의 RGBA 가중치 원본을 읽어 컴포넌트별 텍스처를 생성합니다. */
    class FLandscapeSplatMapSource {
    public:
        static std::shared_ptr<Engine::FLandscapeSplatMapSource> Load(Asset::FAssetManager& Assets, const Core::FString& Path, Core::FString& Error);
        std::shared_ptr<Asset::UTexture2D> BakeWeightmap(Uint32 TileX, Uint32 TileY, Uint32 TileQuads, Uint64 TotalQuadsX, Uint64 TotalQuadsY) const;

    private:
        Core::TStaticArray<Uint8, LandscapeWeightmapChannelCount> Sample(Uint64 GlobalX, Uint64 GlobalY, Uint64 TotalQuadsX, Uint64 TotalQuadsY) const;

        Uint32 mWidth{};
        Uint32 mHeight{};
        Core::TArray<Uint8> mPixels{}; ///< 원본 픽셀을 행 우선 RGBA 바이트 순서로 보관합니다.
    };

}
