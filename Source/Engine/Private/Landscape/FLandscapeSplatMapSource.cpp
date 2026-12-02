#include "FLandscapeSplatMapSource.h"

#include "Asset/FAssetManager.h"
#include "Asset/UTexture2D.h"
#include "Core/FilePath.h"
#include "CoreUObject/Reflection/NewObject.h"

#include <algorithm>
#include <cmath>
#include <d3d11.h>
#include <utility>

namespace Engine {

    std::shared_ptr<Engine::FLandscapeSplatMapSource> FLandscapeSplatMapSource::Load(Asset::FAssetManager& Assets, const Core::FString& Path, Core::FString& Error) {
        Error.clear();
        const auto* Texture{Assets.LoadTexture(Core::FilePath::FromUtf8(Path), Error)};
        if (Texture == nullptr) {
            return {};
        }

        const auto Format{Texture->GetFormat()};
        const bool IsBGRA{Format == Asset::ETextureFormat::BGRA8};
        if (Format != Asset::ETextureFormat::RGBA8 && !IsBGRA) {
            Error = "SplatMap must be an uncompressed RGBA8 or BGRA8 texture.";
            return {};
        }

        const Uint32 Width{Texture->GetSizeX()};
        const Uint32 Height{Texture->GetSizeY()};
        const auto& Pixels{Texture->GetPixels()};
        const Uint64 PixelCount{static_cast<Uint64>(Width) * Height};
        if (PixelCount == 0 || Pixels.size() % LandscapeWeightmapChannelCount != 0 ||
            Pixels.size() / LandscapeWeightmapChannelCount != PixelCount) {
            Error = "SplatMap has invalid pixel data.";
            return {};
        }

        auto Source{std::make_shared<Engine::FLandscapeSplatMapSource>()};
        Source->mWidth = Width;
        Source->mHeight = Height;
        Source->mPixels = Pixels;

        // 가중치 바이트를 보존하고 BGRA 입력만 RGBA 순서로 바꿉니다.
        if (IsBGRA) {
            for (Index_t Offset{}; Offset < Pixels.size(); Offset += LandscapeWeightmapChannelCount) {
                std::swap(Source->mPixels[Offset], Source->mPixels[Offset + 2]);
            }
        }

        return Source;
    }

    Core::TStaticArray<Uint8, LandscapeWeightmapChannelCount> FLandscapeSplatMapSource::Sample(Uint64 GlobalX, Uint64 GlobalY, Uint64 TotalQuadsX, Uint64 TotalQuadsY) const {
        // 전체 지형의 양 끝을 원본 이미지의 첫 텍셀과 마지막 텍셀에 맞춥니다.
        const double ImageX{static_cast<double>(GlobalX) / static_cast<double>(TotalQuadsX) * (mWidth - 1)};
        const double ImageY{static_cast<double>(GlobalY) / static_cast<double>(TotalQuadsY) * (mHeight - 1)};
        const auto Left{static_cast<Index_t>(ImageX)};
        const auto Top{static_cast<Index_t>(ImageY)};
        const auto Right{std::min<Index_t>(Left + 1, mWidth - 1)};
        const auto Bottom{std::min<Index_t>(Top + 1, mHeight - 1)};
        const double FractionX{ImageX - static_cast<double>(Left)};
        const double FractionY{ImageY - static_cast<double>(Top)};

        const auto ReadChannel = [this](Index_t X, Index_t Y, Index_t Channel) {
            const Index_t Offset{(Y * mWidth + X) * LandscapeWeightmapChannelCount + Channel};
            return static_cast<double>(mPixels[Offset]);
        };

        Core::TStaticArray<Uint8, LandscapeWeightmapChannelCount> Weights{};
        for (Index_t Channel{}; Channel < Weights.size(); ++Channel) {
            const double Upper{std::lerp(ReadChannel(Left, Top, Channel), ReadChannel(Right, Top, Channel), FractionX)};
            const double Lower{std::lerp(ReadChannel(Left, Bottom, Channel), ReadChannel(Right, Bottom, Channel), FractionX)};
            Weights[Channel] = static_cast<Uint8>(std::lround(std::lerp(Upper, Lower, FractionY)));
        }

        return Weights;
    }

    std::shared_ptr<Asset::UTexture2D> FLandscapeSplatMapSource::BakeWeightmap(Uint32 TileX, Uint32 TileY, Uint32 TileQuads, Uint64 TotalQuadsX, Uint64 TotalQuadsY) const {
        const Uint64 StartX{static_cast<Uint64>(TileX) * TileQuads};
        const Uint64 StartY{static_cast<Uint64>(TileY) * TileQuads};
        if (mPixels.empty() || TileQuads == 0 || TileQuads >= D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
            StartX + TileQuads > TotalQuadsX || StartY + TileQuads > TotalQuadsY) {
            return {};
        }

        // 이웃 타일은 공유 경계의 전역 격자점을 각각 같은 바이트로 저장합니다.
        const Uint32 Side{TileQuads + 1};
        Core::TArray<Uint8> Pixels(static_cast<Index_t>(Side) * Side * LandscapeWeightmapChannelCount);
        Uint8* NextTexel{Pixels.data()};
        for (Uint32 Y{}; Y < Side; ++Y) {
            for (Uint32 X{}; X < Side; ++X) {
                const auto Weights{Sample(StartX + X, StartY + Y, TotalQuadsX, TotalQuadsY)};
                NextTexel = std::copy(Weights.begin(), Weights.end(), NextTexel);
            }
        }

        auto Weightmap{CoreUObject::NewObject<Asset::UTexture2D>()};
        if (!Weightmap->SetSRGB(false) || !Weightmap->SetPixels(Side, Side, Asset::ETextureFormat::RGBA8, std::move(Pixels))) {
            return {};
        }

        return Weightmap;
    }

}
