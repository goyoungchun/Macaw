#include "Engine/Landscape/ALandscapeProxy.h"
#include "FLandscapeHeightmapSource.h"

#include "Asset/UTexture2D.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/ULandscapeHeightfieldCollisionComponent.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <utility>

namespace Engine {

    /** @brief 프록시가 사용할 공유 텍스처 페이지의 범위 계산 및 픽셀 생성 함수입니다. */
    namespace {

        /** @brief 한 축에서 텍스처 페이지가 덮는 샘플 구간입니다. */
        struct FHeightmapAxis {
            std::int64_t mGlobalOrigin{}; ///< 전체 지형 격자에서 페이지가 시작하는 샘플 좌표입니다.
            Uint32 mSize{}; ///< 양쪽 경계 샘플을 포함한 페이지의 축 길이입니다.
        };

        /**
         * @brief 목표 텍스처 해상도에 맞춰 타일을 포함하는 페이지 구간을 계산합니다.
         * @param[in] Tile 찾을 타일의 전체 지형 좌표입니다.
         * @param[in] RegionStart 영역의 첫 타일 좌표입니다.
         * @param[in] RegionSize 영역의 타일 수입니다.
         * @param[in] Quads 타일 한 변의 쿼드 수입니다.
         * @return 페이지의 시작 샘플 좌표와 샘플 수입니다.
         */
        FHeightmapAxis MakeHeightmapAxis(Uint32 Tile, Uint32 RegionStart, Uint32 RegionSize, Uint32 Quads) {
            constexpr Uint32 TargetTextureSize{1024};
            const Uint32 TilesPerTexture{std::max(1u, (TargetTextureSize - 1) / Quads)};
            const Uint32 PageStart{((Tile - RegionStart) / TilesPerTexture) * TilesPerTexture};
            const Uint32 TileCount{std::min(TilesPerTexture, RegionSize - PageStart)};
            const std::int64_t Origin{static_cast<std::int64_t>(RegionStart + PageStart) * Quads};

            return {Origin, TileCount * Quads + 1};
        }

        /**
         * @brief 텍스처 축에 타일의 양쪽 끝 샘플을 포함할 수 있는지 확인합니다.
         * @param[in] Origin 텍스처 안에서 타일의 시작 샘플 좌표입니다.
         * @param[in] Size 텍스처 축의 샘플 수입니다.
         * @param[in] Quads 타일의 이 축 쿼드 수입니다.
         * @return 두 경계 샘플이 모두 텍스처 안에 있으면 true입니다.
         */
        bool ContainsHeightmapSpan(std::int64_t Origin, Uint32 Size, Uint32 Quads) {
            return Origin >= 0 && Origin + Quads < Size;
        }

        /**
         * @brief 주변 샘플로 법선을 계산하여 높이와 법선을 RGBA8 페이지에 저장합니다.
         * @param[in] X 페이지의 X축 시작과 크기입니다.
         * @param[in] Y 페이지의 Y축 시작과 크기입니다.
         * @param[in] Encoding 높이를 16비트로 변환할 범위입니다.
         * @return R·G에 높이 상위·하위 바이트, B·A에 법선 X·Y를 기록한 페이지입니다.
         */
        Core::TArray<Uint8> BakeHeightmap(const FHeightmapAxis& X, const FHeightmapAxis& Y, const Engine::FLandscapeHeightEncoding& Encoding, const std::function<float(std::int64_t, std::int64_t)>& SampleHeight) {
            constexpr Uint8 FlatNormal{128};
            Core::TArray<Uint8> Pixels{};
            Pixels.resize(static_cast<Index_t>(X.mSize) * Y.mSize * Engine::LandscapeHeightmapBytesPerTexel);

            if (Encoding.mMinimum == Encoding.mMaximum) {
                for (Index_t Index{}; Index < Pixels.size(); Index += Engine::LandscapeHeightmapBytesPerTexel) {
                    Pixels[Index + 2] = FlatNormal;
                    Pixels[Index + 3] = FlatNormal;
                }

                return Pixels;
            }

            const Uint32 Stride{X.mSize + 2};
            Core::TArray<std::uint16_t> Heights{};
            Heights.resize(static_cast<Index_t>(Stride) * (Y.mSize + 2));

            for (Uint32 Row{}; Row < Y.mSize + 2; ++Row) {
                const std::int64_t GlobalY{Y.mGlobalOrigin + Row - 1};
                for (Uint32 Column{}; Column < Stride; ++Column) {
                    const float Height{SampleHeight(X.mGlobalOrigin + Column - 1, GlobalY)};
                    Heights[static_cast<Index_t>(Row) * Stride + Column] = Encoding.Encode(Height);
                }
            }

            constexpr double HalfQuadsPerMeter{0.5 / Engine::LandscapeQuadSize.GetBase()};
            constexpr double NormalScale{127.0};

            for (Uint32 Row{}; Row < Y.mSize; ++Row) {
                for (Uint32 Column{}; Column < X.mSize; ++Column) {
                    const Index_t Center{static_cast<Index_t>(Row + 1) * Stride + Column + 1};
                    const std::uint16_t Height{Heights[Center]};
                    const double NormalX{(static_cast<double>(Encoding.Decode(Heights[Center - 1])) - Encoding.Decode(Heights[Center + 1])) * HalfQuadsPerMeter};
                    const double NormalY{(static_cast<double>(Encoding.Decode(Heights[Center - Stride])) - Encoding.Decode(Heights[Center + Stride])) * HalfQuadsPerMeter};
                    const double Scale{NormalScale / std::sqrt(NormalX * NormalX + NormalY * NormalY + 1.0)};
                    auto* Pixel{Pixels.data() + (static_cast<Index_t>(Row) * X.mSize + Column) * Engine::LandscapeHeightmapBytesPerTexel};

                    Pixel[0] = static_cast<Uint8>(Height >> 8);
                    Pixel[1] = static_cast<Uint8>(Height & 0xffu);
                    Pixel[2] = static_cast<Uint8>(FlatNormal + std::lround(NormalX * Scale));
                    Pixel[3] = static_cast<Uint8>(FlatNormal + std::lround(NormalY * Scale));
                }
            }

            return Pixels;
        }

    }

    bool ALandscapeProxy::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Root{ CoreUObject::NewObject<Engine::USceneComponent>() };
        Root->SetName("SceneComponent");

        return AddComponent(std::move(Root));
    }

    bool ALandscapeProxy::RemoveComponent(Engine::UActorComponent* Component) {
        if (const auto* Collision{CoreUObject::Cast<Engine::ULandscapeHeightfieldCollisionComponent>(Component)}; Collision != nullptr && Collision->GetOwner() == this && Collision->GetRenderComponent() != nullptr) {
            return false;
        }

        if (const auto* Tile{CoreUObject::Cast<Engine::ULandscapeComponent>(Component)}; Tile != nullptr && Tile->GetOwner() == this) {
            if (auto* Collision{Tile->GetCollisionComponent()}; Collision != nullptr && !APartitionActor::RemoveComponent(Collision)) {
                return false;
            }
        }

        return APartitionActor::RemoveComponent(Component);
    }

    Core::TArray<CoreUObject::TObjectRef<Engine::ULandscapeComponent>> ALandscapeProxy::GetLandscapeComponents() const {
        return mLandscapeComponents;
    }

    Core::TArray<CoreUObject::TObjectRef<Engine::ULandscapeHeightfieldCollisionComponent>> ALandscapeProxy::GetCollisionComponents() const {
        return mCollisionComponents;
    }

    bool ALandscapeProxy::CreateCollisionComponent(Engine::ULandscapeComponent& Tile) {
        auto Collision{CoreUObject::NewObject<Engine::ULandscapeHeightfieldCollisionComponent>()};
        if (Collision == nullptr || !Collision->SetName(Tile.GetName() + "_Collision")) {
            return false;
        }

        Collision->mRenderComponent = CoreUObject::MakeObjectRef(&Tile);
        if (!AddComponent(std::move(Collision))) {
            return false;
        }

        const auto* Registered{Tile.GetCollisionComponent()};

        return Registered != nullptr && Registered->GetBodySetup() != nullptr;
    }

    void ALandscapeProxy::RegisterLandscapeComponent(Engine::ULandscapeComponent& Tile) {
        mLandscapeComponents.push_back(CoreUObject::MakeObjectRef(&Tile));
    }

    void ALandscapeProxy::UnregisterLandscapeComponent(Engine::ULandscapeComponent& Tile) {
        std::erase(mLandscapeComponents, CoreUObject::MakeObjectRef(&Tile));
    }

    void ALandscapeProxy::RegisterCollisionComponent(Engine::ULandscapeHeightfieldCollisionComponent& Collision) {
        mCollisionComponents.push_back(CoreUObject::MakeObjectRef(&Collision));
    }

    void ALandscapeProxy::UnregisterCollisionComponent(Engine::ULandscapeHeightfieldCollisionComponent& Collision) {
        std::erase(mCollisionComponents, CoreUObject::MakeObjectRef(&Collision));
    }

    Engine::FLandscapeHeightmapRegion ALandscapeProxy::AcquireHeightmapRegion(Uint32 TileX, Uint32 TileY, Uint32 Quads) {
        const std::int64_t GlobalX{static_cast<std::int64_t>(TileX) * Quads};
        const std::int64_t GlobalY{static_cast<std::int64_t>(TileY) * Quads};

        for (const auto& Heightmap : mHeightmaps) {
            const std::int64_t X{GlobalX - Heightmap.mGlobalOriginX};
            const std::int64_t Y{GlobalY - Heightmap.mGlobalOriginY};

            if (ContainsHeightmapSpan(X, Heightmap.mTexture->GetSizeX(), Quads) && ContainsHeightmapSpan(Y, Heightmap.mTexture->GetSizeY(), Quads)) {
                return {CoreUObject::MakeObjectRef(Heightmap.mTexture), static_cast<Uint32>(X), static_cast<Uint32>(Y), Quads + 1, Heightmap.mHeightEncoding};
            }
        }

        Uint32 StartX{TileX};
        Uint32 StartY{TileY};
        Uint32 CountX{1};
        Uint32 CountY{1};

        const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(this)};
        if (Proxy != nullptr) {
            const Uint32 RegionStartX{static_cast<Uint32>(Proxy->GetRegionStartX())};
            const Uint32 RegionStartY{static_cast<Uint32>(Proxy->GetRegionStartY())};
            const Uint32 RegionSizeX{static_cast<Uint32>(Proxy->GetRegionSizeX())};
            const Uint32 RegionSizeY{static_cast<Uint32>(Proxy->GetRegionSizeY())};

            if (TileX >= RegionStartX && TileY >= RegionStartY && TileX - RegionStartX < RegionSizeX && TileY - RegionStartY < RegionSizeY) {
                StartX = RegionStartX;
                StartY = RegionStartY;
                CountX = RegionSizeX;
                CountY = RegionSizeY;
            }
        }

        const auto X{MakeHeightmapAxis(TileX, StartX, CountX, Quads)};
        const auto Y{MakeHeightmapAxis(TileY, StartY, CountY, Quads)};
        std::shared_ptr<Asset::UTexture2D> Texture{CoreUObject::NewObject<Asset::UTexture2D>()};
        auto* Landscape{Proxy != nullptr ? Proxy->GetLandscapeActor().Get() : CoreUObject::Cast<Engine::ALandscape>(this)};
        auto* World{GetWorld()};
        const Uint64 QuadsX{Proxy != nullptr ? Proxy->mHeightmapQuadsX : (Landscape != nullptr ? Landscape->GetSizeXInQuads() : 0)};
        const Uint64 QuadsY{Proxy != nullptr ? Proxy->mHeightmapQuadsY : (Landscape != nullptr ? Landscape->GetSizeYInQuads() : 0)};
        const auto* Source{Landscape != nullptr && World != nullptr && QuadsX != 0 && QuadsY != 0 ? Landscape->ResolveHeightmapSource(World->GetAssets()) : nullptr};
        const bool Sculpted{Landscape != nullptr && !Landscape->mHeightEdits.empty()};
        const auto Encoding{Sculpted ? Landscape->GetSculptHeightEncoding(Source) : (Source != nullptr ? Source->GetHeightEncoding() : Engine::FLandscapeHeightEncoding{})};
        const auto SampleHeight{[&](std::int64_t SampleX, std::int64_t SampleY) {
            return Landscape != nullptr ? Landscape->SampleHeight(Source, SampleX, SampleY, QuadsX, QuadsY, mFlipHeightmapY) : 0.0f;
        }};

        if (!Texture->SetOuter(this) || !Texture->SetSRGB(false) || !Texture->SetPixels(X.mSize, Y.mSize, Asset::ETextureFormat::RGBA8, BakeHeightmap(X, Y, Encoding, SampleHeight))) {
            return {};
        }

        const auto Reference{CoreUObject::MakeObjectRef(Texture)};
        mHeightmaps.push_back({std::move(Texture), X.mGlobalOrigin, Y.mGlobalOrigin, Encoding});

        return {Reference, static_cast<Uint32>(GlobalX - X.mGlobalOrigin), static_cast<Uint32>(GlobalY - Y.mGlobalOrigin), Quads + 1, Encoding};
    }

    void ALandscapeProxy::RefreshHeightmapPages(const Engine::ALandscape& Landscape, const Engine::FLandscapeHeightmapSource* Source, Int32 MinX, Int32 MinY, Int32 MaxX, Int32 MaxY) {
        const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(this)};
        const Uint64 QuadsX{Proxy != nullptr ? Proxy->mHeightmapQuadsX : Landscape.GetSizeXInQuads()};
        const Uint64 QuadsY{Proxy != nullptr ? Proxy->mHeightmapQuadsY : Landscape.GetSizeYInQuads()};
        const auto Encoding{Landscape.GetSculptHeightEncoding(Source)};
        const auto SampleHeight{[&](std::int64_t X, std::int64_t Y) {
            return Landscape.SampleHeight(Source, X, Y, QuadsX, QuadsY, mFlipHeightmapY);
        }};

        for (auto& Page : mHeightmaps) {
            const Uint32 Width{Page.mTexture->GetSizeX()};
            const Uint32 Height{Page.mTexture->GetSizeY()};
            const std::int64_t Right{Page.mGlobalOriginX + Width - 1};
            const std::int64_t Bottom{Page.mGlobalOriginY + Height - 1};
            const bool EncodingChanged{Page.mHeightEncoding.mMinimum != Encoding.mMinimum || Page.mHeightEncoding.mMaximum != Encoding.mMaximum};
            const std::int64_t StartX{EncodingChanged ? Page.mGlobalOriginX : std::max<std::int64_t>(Page.mGlobalOriginX, static_cast<std::int64_t>(MinX) - 1)};
            const std::int64_t StartY{EncodingChanged ? Page.mGlobalOriginY : std::max<std::int64_t>(Page.mGlobalOriginY, static_cast<std::int64_t>(MinY) - 1)};
            const std::int64_t EndX{EncodingChanged ? Right : std::min<std::int64_t>(Right, static_cast<std::int64_t>(MaxX) + 1)};
            const std::int64_t EndY{EncodingChanged ? Bottom : std::min<std::int64_t>(Bottom, static_cast<std::int64_t>(MaxY) + 1)};
            if (StartX > EndX || StartY > EndY) {
                continue;
            }

            const FHeightmapAxis X{StartX, static_cast<Uint32>(EndX - StartX + 1)};
            const FHeightmapAxis Y{StartY, static_cast<Uint32>(EndY - StartY + 1)};
            auto Pixels{BakeHeightmap(X, Y, Encoding, SampleHeight)};
            if (X.mSize != Width || Y.mSize != Height) {
                auto PagePixels{Page.mTexture->GetPixels()};
                const Index_t OffsetX{static_cast<Index_t>(StartX - Page.mGlobalOriginX)};
                const Index_t OffsetY{static_cast<Index_t>(StartY - Page.mGlobalOriginY)};
                const Index_t RowBytes{static_cast<Index_t>(X.mSize) * Engine::LandscapeHeightmapBytesPerTexel};
                for (Index_t Row{}; Row < Y.mSize; ++Row) {
                    std::memcpy(PagePixels.data() + ((OffsetY + Row) * Width + OffsetX) * Engine::LandscapeHeightmapBytesPerTexel, Pixels.data() + Row * RowBytes, RowBytes);
                }
                Pixels = std::move(PagePixels);
            }

            if (!Page.mTexture->SetPixels(Width, Height, Asset::ETextureFormat::RGBA8, std::move(Pixels))) {
                continue;
            }

            Page.mHeightEncoding = Encoding;
            const auto Texture{CoreUObject::MakeObjectRef(Page.mTexture)};

            for (const auto& Reference : mLandscapeComponents) {
                auto* Tile{Reference.Get()};
                if (Tile == nullptr || Tile->GetHeightmapRegion().mTexture != Texture) {
                    continue;
                }

                const auto& Region{Tile->GetHeightmapRegion()};
                const std::int64_t TileX{Page.mGlobalOriginX + Region.mOriginX};
                const std::int64_t TileY{Page.mGlobalOriginY + Region.mOriginY};
                const bool HeightsChanged{EncodingChanged || (TileX <= MaxX && TileY <= MaxY && TileX + Region.mSamplesPerSide - 1 >= MinX && TileY + Region.mSamplesPerSide - 1 >= MinY)};
                Tile->RefreshHeightmap(Encoding, HeightsChanged);
            }
        }
    }

    void ALandscapeProxy::FinishHeightmapCollision() {
        for (const auto& Reference : mLandscapeComponents) {
            if (auto* Tile{Reference.Get()}) {
                Tile->FinishHeightmapCollision();
            }
        }
    }

    Engine::FLandscapeWeightmapData ALandscapeProxy::AcquireWeightmap(Uint32 TileX, Uint32 TileY, Uint32 Quads) {
        const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(this)};
        auto* Landscape{Proxy != nullptr ? Proxy->GetLandscapeActor().Get() : CoreUObject::Cast<Engine::ALandscape>(this)};
        auto* World{GetWorld()};
        auto* Assets{World != nullptr ? World->GetAssets() : nullptr};
        if (Landscape == nullptr || Assets == nullptr) {
            return {};
        }

        // 기존 타일에는 영역을 빌드할 때 기록한 전체 지형의 격자 크기를 사용합니다.
        const Uint64 QuadsX{Proxy != nullptr && Proxy->mHeightmapQuadsX != 0 ? Proxy->mHeightmapQuadsX : Landscape->GetSizeXInQuads()};
        const Uint64 QuadsY{Proxy != nullptr && Proxy->mHeightmapQuadsY != 0 ? Proxy->mHeightmapQuadsY : Landscape->GetSizeYInQuads()};
        return Landscape->BakeComponentWeightmap(*Assets, TileX, TileY, Quads, QuadsX, QuadsY);
    }

    void ALandscapeProxy::ReleaseUnusedHeightmap(CoreUObject::TObjectRef<Asset::UTexture2D> Texture) {
        const auto* Object{Texture.Get()};
        if (Object == nullptr || std::ranges::any_of(mLandscapeComponents, [Texture](const auto& Component) {
            const auto* Tile{Component.Get()};

            return Tile != nullptr && Tile->GetHeightmapRegion().mTexture == Texture;
        })) {
            return;
        }

        std::erase_if(mHeightmaps, [Object](const FHeightmapTexture& Heightmap) {
            return Heightmap.mTexture.get() == Object;
        });
    }

    std::shared_ptr<Asset::UTexture2D> ALandscapeProxy::RetainHeightmap(CoreUObject::TObjectRef<Asset::UTexture2D> Texture) const {
        const auto* Object{Texture.Get()};
        const auto Found{std::ranges::find_if(mHeightmaps, [Object](const FHeightmapTexture& Heightmap) {
            return Heightmap.mTexture.get() == Object;
        })};

        return Found != mHeightmaps.end() ? Found->mTexture : nullptr;
    }

}
