#pragma once

#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"

#include <memory>

namespace Asset {
    class UMaterial;
    class UTexture2D;
}

namespace Engine {

    inline constexpr Index_t LandscapeWeightmapChannelCount{4};

    /** @brief 타일이 보유하는 가중치 텍스처와 머티리얼 레이어의 채널 배치입니다. */
    struct FLandscapeWeightmapData {
        std::shared_ptr<Asset::UTexture2D> mTexture{};
        CoreUObject::TObjectRef<Asset::UMaterial> mMaterial{};
        Core::TStaticArray<Uint32, LandscapeWeightmapChannelCount> mChannelsByMaterialLayer{}; ///< 머티리얼 순서에 대응하는 RGBA 인덱스입니다.
    };

}
