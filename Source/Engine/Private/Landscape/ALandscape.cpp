#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/ULandscapeSubsystem.h"
#include "Engine/Landscape/FLandscapeComponentSceneProxy.h"
#include "FLandscapeHeightmapSource.h"
#include "FLandscapeSplatMapSource.h"

#include "Asset/FAssetManager.h"
#include "Asset/UMaterial.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <string>
#include <utility>

namespace Engine {

    /** @brief 지형 생성 및 높이맵 로드 진단에 사용하는 로그 범주입니다. */
    namespace {
        constexpr Int32 HeightEditBlockSide{32};
        DEFINE_LOG_CATEGORY_STATIC(LogLandscape, Log, All); ///< 높이맵 로딩 실패를 기록하는 로그 범주입니다.
    }

    Core::TArray<CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy>> ALandscape::GetStreamingProxies() const {
        const Engine::UWorld* World{ GetWorld() };
        const auto* Subsystem{ World != nullptr ? World->GetSubsystem<Engine::ULandscapeSubsystem>() : nullptr };
        const Engine::FLandscapeInfo* Info{ Subsystem != nullptr && !IsPendingDestroy() ? Subsystem->FindLandscapeInfo(*this) : nullptr };

        if (Info == nullptr) {
            return {};
        }

        Core::TArray<CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy>> Proxies{};
        Proxies.reserve(Info->GetStreamingProxies().size());

        for (const auto& ProxyRef : Info->GetStreamingProxies()) {
            if (const auto* Proxy{ ProxyRef.Get() }; Proxy != nullptr && !Proxy->IsPendingDestroy()) {
                Proxies.push_back(ProxyRef);
            }
        }

        return Proxies;
    }

    bool ALandscape::BuildLandscape(Core::FString& Error) {
        Error.clear();
        Engine::UWorld* World{ GetWorld() };

        if (World == nullptr || IsPendingDestroy() || World->GetPlayState() != Engine::EWorldPlayState::Stopped || World->IsDispatching()) {
            Error = "Landscape must be in a stopped world to build its regions.";

            return false;
        }

        constexpr Uint64 MaxComponents{ 16384 };
        const Uint64 ComponentCount{ static_cast<Uint64>(mComponentCountX) * static_cast<Uint64>(mComponentCountY) };

        if (ComponentCount > MaxComponents) {
            Error = "Landscape exceeds the build limit of " + std::to_string(MaxComponents) + " components.";

            return false;
        }

        // 기존 프록시를 교체하기 전에 공유 격자를 확보해 생성에 실패해도 기존 지형을 보존합니다.
        const auto Grid{Engine::AcquireLandscapeGrid(static_cast<Uint32>(GetQuadsPerComponentSide()))};
        if (Grid == nullptr) {
            Error = "Could not build Landscape render grid. The limit is 1024 quads per component side.";

            return false;
        }

        mHeightmapError.clear();
        if (!mHeightmapPath.empty() && ResolveHeightmapSource(World->GetAssets()) == nullptr) {
            Error = mHeightmapError.empty() ? "Could not open the Height Map without a project asset manager." : mHeightmapError;

            return false;
        }

        Core::TArray<Engine::FLandscapeSection> Sections{ { 0, 0 } };

        if (mSectionsPerComponent == Engine::ELandscapeSectionsPerComponent::Four) {
            Sections.emplace_back(1, 0);
            Sections.emplace_back(0, 1);
            Sections.emplace_back(1, 1);
        }

        // 재분할할 때 원본과 매핑을 다시 해석하고, 실패하면 기존 타일의 설정을 복원합니다.
        auto PreviousSplatData{std::exchange(mSplatData, FSplatData{})};
        const auto ExistingProxies{ GetStreamingProxies() };
        Core::TArray<CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy>> NewProxies{};
        Engine::UWorld::FDispatchScope Dispatch{ World };
        const auto DestroyProxies{ [World](const Core::TArray<CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy>>& Proxies) {
            for (const auto& Proxy : Proxies) {
                World->DestroyActor(Proxy);
            }
        } };

        for (Int32 Y{}; Y < mComponentCountY; Y += mProxySizeInComponents) {
            const Int32 SizeY{ std::min(mProxySizeInComponents, mComponentCountY - Y) };

            for (Int32 X{}; X < mComponentCountX; X += mProxySizeInComponents) {
                const Int32 SizeX{ std::min(mProxySizeInComponents, mComponentCountX - X) };
                auto* Proxy{ CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(World->SpawnActor(Engine::ALandscapeStreamingProxy::StaticClass())) };

                if (Proxy != nullptr) {
                    NewProxies.push_back(CoreUObject::MakeObjectRef(Proxy));

                    if (InitializeStreamingProxy(*Proxy, X, Y, SizeX, SizeY, Sections)) {
                        continue;
                    }
                }

                DestroyProxies(NewProxies);
                mSplatData = std::move(PreviousSplatData);
                Error = "Could not build Landscape region at tile (" + std::to_string(X) + ", " + std::to_string(Y) + ").";

                return false;
            }
        }

        DestroyProxies(ExistingProxies);

        return true;
    }

    bool ALandscape::SculptHeight(const Engine::ULandscapeComponent& HitTile, std::span<const FVector2> Centers, float Radius, float Falloff, float Amount) {
        const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(HitTile.GetOwner())};
        const bool OwnsTile{Proxy != nullptr ? Proxy->GetLandscapeActor().Get() == this : HitTile.GetOwner() == this};
        const Uint64 QuadsX{Proxy != nullptr ? Proxy->mHeightmapQuadsX : GetSizeXInQuads()};
        const Uint64 QuadsY{Proxy != nullptr ? Proxy->mHeightmapQuadsY : GetSizeYInQuads()};
        Engine::UWorld* World{GetWorld()};

        if (World == nullptr || World->IsDispatching() || World->GetPlayState() != Engine::EWorldPlayState::Stopped || IsPendingDestroy() || !OwnsTile || QuadsX == 0 || QuadsY == 0 || QuadsX >= std::numeric_limits<Int32>::max() || QuadsY >= std::numeric_limits<Int32>::max() || !std::isfinite(Radius) || Radius <= 0.0f || !std::isfinite(Falloff) || !std::isfinite(Amount) || Amount == 0.0f) {
            return false;
        }

        const auto* Source{ResolveHeightmapSource(World->GetAssets())};
        const auto Encoding{GetSculptHeightEncoding(Source)};
        const bool FlipY{Proxy != nullptr ? Proxy->mFlipHeightmapY : mFlipHeightmapY};
        const float InnerRadius{Radius * (1.0f - std::clamp(Falloff, 0.0f, 1.0f))};
        const Int32 LastX{static_cast<Int32>(QuadsX)};
        const Int32 LastY{static_cast<Int32>(QuadsY)};
        Int32 MinX{LastX};
        Int32 MinY{LastY};
        Int32 MaxX{-1};
        Int32 MaxY{-1};

        for (const FVector2& Center : Centers) {
            if (!std::isfinite(Center.x) || !std::isfinite(Center.y) || Center.x + Radius < 0.0f || Center.y + Radius < 0.0f || static_cast<double>(Center.x) - Radius > LastX || static_cast<double>(Center.y) - Radius > LastY) {
                continue;
            }

            const Int32 StartX{static_cast<Int32>(std::max(0.0, std::ceil(static_cast<double>(Center.x) - Radius)))};
            const Int32 StartY{static_cast<Int32>(std::max(0.0, std::ceil(static_cast<double>(Center.y) - Radius)))};
            const Int32 EndX{static_cast<Int32>(std::min(static_cast<double>(LastX), std::floor(static_cast<double>(Center.x) + Radius)))};
            const Int32 EndY{static_cast<Int32>(std::min(static_cast<double>(LastY), std::floor(static_cast<double>(Center.y) + Radius)))};

            for (Int32 Y{StartY}; Y <= EndY; ++Y) {
                for (Int32 X{StartX}; X <= EndX; ++X) {
                    const float Distance{std::hypot(static_cast<float>(X) - Center.x, static_cast<float>(Y) - Center.y)};
                    if (Distance >= Radius) {
                        continue;
                    }

                    const float Alpha{Distance <= InnerRadius ? 1.0f : (Radius - Distance) / (Radius - InnerRadius)};
                    const float Weight{Alpha * Alpha * (3.0f - 2.0f * Alpha)};
                    const Int32 BlockX{X / HeightEditBlockSide};
                    const Int32 BlockY{Y / HeightEditBlockSide};
                    const Index_t Index{static_cast<Index_t>(Y % HeightEditBlockSide) * HeightEditBlockSide + X % HeightEditBlockSide};
                    const auto* Block{FindHeightEditBlock(BlockX, BlockY)};
                    const float Previous{Block != nullptr && Index < Block->mDeltas.size() ? Block->mDeltas[Index] : 0.0f};
                    const std::int64_t SourceY{FlipY ? LastY - Y : Y};
                    const double Base{Source != nullptr ? Source->Sample(X, SourceY, QuadsX, QuadsY) : 0.0f};
                    const double Low{std::max<double>(Encoding.mMinimum - Base, std::numeric_limits<float>::lowest())};
                    const double High{std::min<double>(Encoding.mMaximum - Base, std::numeric_limits<float>::max())};
                    const float Next{static_cast<float>(std::clamp(Previous + static_cast<double>(Amount) * Weight, Low, High))};
                    if (Previous == Next) {
                        continue;
                    }

                    AddHeightEditBlock(BlockX, BlockY).mDeltas[Index] = Next;
                    MinX = std::min(MinX, X);
                    MinY = std::min(MinY, Y);
                    MaxX = std::max(MaxX, X);
                    MaxY = std::max(MaxY, Y);
                }
            }
        }

        if (MaxX < MinX) {
            return false;
        }

        RefreshSculptHeight(Source, MinX, MinY, MaxX, MaxY);

        return true;
    }

    void ALandscape::FinishSculptHeight() {
        FinishHeightmapCollision();
        for (const auto& Reference : GetStreamingProxies()) {
            if (auto* Proxy{Reference.Get()}) {
                Proxy->FinishHeightmapCollision();
            }
        }
    }

    void ALandscape::RefreshSculptHeight(const Engine::FLandscapeHeightmapSource* Source, Int32 MinX, Int32 MinY, Int32 MaxX, Int32 MaxY) {
        RefreshHeightmapPages(*this, Source, MinX, MinY, MaxX, MaxY);
        for (const auto& Reference : GetStreamingProxies()) {
            if (auto* Proxy{Reference.Get()}) {
                Proxy->RefreshHeightmapPages(*this, Source, MinX, MinY, MaxX, MaxY);
            }
        }
    }

    const Engine::FLandscapeHeightEditBlock* ALandscape::FindHeightEditBlock(Int32 X, Int32 Y) const {
        const auto Key{std::pair{Y, X}};
        const auto Entry{std::ranges::lower_bound(mHeightEdits, Key, {}, [](const auto& Block) {
            return std::pair{Block.mY, Block.mX};
        })};

        return Entry != mHeightEdits.end() && Entry->mX == X && Entry->mY == Y ? &*Entry : nullptr;
    }

    Engine::FLandscapeHeightEditBlock& ALandscape::AddHeightEditBlock(Int32 X, Int32 Y) {
        const auto Key{std::pair{Y, X}};
        auto Entry{std::ranges::lower_bound(mHeightEdits, Key, {}, [](const auto& Block) {
            return std::pair{Block.mY, Block.mX};
        })};

        if (Entry == mHeightEdits.end() || Entry->mX != X || Entry->mY != Y) {
            Entry = mHeightEdits.emplace(Entry);
            Entry->mX = X;
            Entry->mY = Y;
        }

        Entry->mDeltas.resize(HeightEditBlockSide * HeightEditBlockSide);

        return *Entry;
    }

    float ALandscape::SampleHeight(const Engine::FLandscapeHeightmapSource* Source, std::int64_t X, std::int64_t Y, Uint64 QuadsX, Uint64 QuadsY, bool FlipY) const {
        const std::int64_t SampleX{std::clamp<std::int64_t>(X, 0, static_cast<std::int64_t>(QuadsX))};
        const std::int64_t SampleY{std::clamp<std::int64_t>(Y, 0, static_cast<std::int64_t>(QuadsY))};
        const std::int64_t SourceY{FlipY ? static_cast<std::int64_t>(QuadsY) - SampleY : SampleY};
        const float Base{Source != nullptr && QuadsX != 0 && QuadsY != 0 ? Source->Sample(SampleX, SourceY, QuadsX, QuadsY) : 0.0f};
        const auto* Block{FindHeightEditBlock(static_cast<Int32>(SampleX / HeightEditBlockSide), static_cast<Int32>(SampleY / HeightEditBlockSide))};
        const Index_t Index{static_cast<Index_t>(SampleY % HeightEditBlockSide) * HeightEditBlockSide + SampleX % HeightEditBlockSide};

        return Block != nullptr && Index < Block->mDeltas.size() ? Base + Block->mDeltas[Index] : Base;
    }

    Engine::FLandscapeHeightEncoding ALandscape::GetSculptHeightEncoding(const Engine::FLandscapeHeightmapSource* Source) const {
        const auto Base{Source != nullptr ? Source->GetHeightEncoding() : Engine::FLandscapeHeightEncoding{}};
        const double Padding{std::max(256.0, (static_cast<double>(Base.mMaximum) - Base.mMinimum) * 0.25)};
        const float Minimum{static_cast<float>(std::max<double>(Base.mMinimum - Padding, std::numeric_limits<float>::lowest()))};
        const double UpperPadding{Base.mMinimum == Base.mMaximum ? Padding * (32767.0 / 32768.0) : Padding};
        const float Maximum{static_cast<float>(std::min<double>(Base.mMaximum + UpperPadding, std::numeric_limits<float>::max()))};

        return {Minimum, Maximum};
    }

    void ALandscape::SetHeightmapPath(Core::FString Path) {
        mHeightmapPath = std::move(Path);
        mHeightmapSource.reset();
        mHeightmapError.clear();
    }

    const Core::FString& ALandscape::GetLandscapeMaterialPath() const {
        return mLandscapeMaterialPath;
    }

    const Core::FString& ALandscape::GetSplatMapPath() const {
        return mSplatMapPath;
    }

    Core::TStaticArray<Core::FName, 4> ALandscape::GetSplatLayerNamesByChannel() const {
        return {
            Core::FName{mSplatLayerR},
            Core::FName{mSplatLayerG},
            Core::FName{mSplatLayerB},
            Core::FName{mSplatLayerA},
        };
    }

    void ALandscape::ResolveSplatData(Asset::FAssetManager& Assets) {
        if (mSplatData.mResolved) {
            return;
        }

        mSplatData.mResolved = true;
        if (mLandscapeMaterialPath.empty() && mSplatMapPath.empty()) {
            return;
        }
        if (mLandscapeMaterialPath.empty() || mSplatMapPath.empty()) {
            MACAW_LOG(LogLandscape, Warning, "Landscape Splat needs both a material and a Splat Map.");
            return;
        }

        Core::FString Error{};
        auto* Material{Assets.LoadMaterial(Core::FilePath::FromUtf8(mLandscapeMaterialPath), Error)};
        if (Material == nullptr) {
            MACAW_LOG(LogLandscape, Warning, "Could not load Landscape material '{}': {}", mLandscapeMaterialPath, Error);
            return;
        }

        const auto& Layers{Material->GetLandscapeLayers()};
        const auto ChannelNames{GetSplatLayerNamesByChannel()};
        if (Layers.size() != ChannelNames.size()) {
            MACAW_LOG(LogLandscape, Warning, "Landscape material '{}' must define four Splat layers.", mLandscapeMaterialPath);
            return;
        }

        // 머티리얼 레이어의 순서가 바뀌어도 이름에 해당하는 원본 채널을 사용합니다.
        Core::TStaticArray<Uint32, LandscapeWeightmapChannelCount> Channels{};
        for (Index_t LayerIndex{}; LayerIndex < Layers.size(); ++LayerIndex) {
            const auto& Name{Layers[LayerIndex].mLayerName};
            const auto Channel{std::ranges::find(ChannelNames, Name)};
            if (Channel == ChannelNames.end()) {
                MACAW_LOG(LogLandscape, Warning, "Landscape layer '{}' is missing from the Splat Map channel mapping.", Name.ToString());
                return;
            }

            Channels[LayerIndex] = static_cast<Uint32>(Channel - ChannelNames.begin());
        }

        auto Source{Engine::FLandscapeSplatMapSource::Load(Assets, mSplatMapPath, Error)};
        if (Source == nullptr) {
            MACAW_LOG(LogLandscape, Warning, "Could not load Landscape Splat Map '{}': {}", mSplatMapPath, Error);
            return;
        }

        mSplatData.mSource = std::move(Source);
        mSplatData.mMaterial = CoreUObject::MakeObjectRef(Material);
        mSplatData.mChannelsByMaterialLayer = Channels;
    }

    Engine::FLandscapeWeightmapData ALandscape::BakeComponentWeightmap(Asset::FAssetManager& Assets, Uint32 TileX, Uint32 TileY, Uint32 Quads, Uint64 TotalQuadsX, Uint64 TotalQuadsY) {
        ResolveSplatData(Assets);
        if (mSplatData.mSource == nullptr || mSplatData.mMaterial == nullptr) {
            return {};
        }

        auto Texture{mSplatData.mSource->BakeWeightmap(TileX, TileY, Quads, TotalQuadsX, TotalQuadsY)};
        if (Texture == nullptr) {
            MACAW_LOG(LogLandscape, Warning, "Could not bake Landscape Weightmap for tile ({}, {}).", TileX, TileY);
            return {};
        }

        return {std::move(Texture), mSplatData.mMaterial, mSplatData.mChannelsByMaterialLayer};
    }

    void ALandscape::SetFlipHeightmapY(bool Flip) {
        mFlipHeightmapY = Flip;
    }

    void ALandscape::SetCollisionTessFlag(bool Set) {
        mSetCollisionTessFlag = Set;
    }

    Int32 ALandscape::GetComponentCountX() const {
        return mComponentCountX;
    }

    bool ALandscape::SetComponentCountX(Int32 Count) {
        if (Count <= 0) {
            return false;
        }

        mComponentCountX = Count;

        return true;
    }

    Int32 ALandscape::GetComponentCountY() const {
        return mComponentCountY;
    }

    bool ALandscape::SetComponentCountY(Int32 Count) {
        if (Count <= 0) {
            return false;
        }

        mComponentCountY = Count;

        return true;
    }

    Int32 ALandscape::GetProxySizeInComponents() const {
        return mProxySizeInComponents;
    }

    bool ALandscape::SetProxySizeInComponents(Int32 Size) {
        if (Size <= 0) {
            return false;
        }

        mProxySizeInComponents = Size;

        return true;
    }

    Engine::ELandscapeSectionsPerComponent ALandscape::GetSectionsPerComponent() const {
        return mSectionsPerComponent;
    }

    bool ALandscape::SetSectionsPerComponent(Engine::ELandscapeSectionsPerComponent Sections) {
        if (Sections != Engine::ELandscapeSectionsPerComponent::One && Sections != Engine::ELandscapeSectionsPerComponent::Four) {
            return false;
        }

        mSectionsPerComponent = Sections;

        return true;
    }

    Int32 ALandscape::GetQuadsPerSection() const {
        return mQuadsPerSection;
    }

    bool ALandscape::SetQuadsPerSection(Int32 Quads) {
        if (Quads <= 0 || !std::has_single_bit(static_cast<Uint32>(Quads) + Uint32{1})) {
            return false;
        }

        mQuadsPerSection = Quads;

        return true;
    }

    Uint64 ALandscape::GetSizeXInQuads() const {
        return static_cast<Uint64>(mComponentCountX) * GetQuadsPerComponentSide();
    }

    Uint64 ALandscape::GetSizeYInQuads() const {
        return static_cast<Uint64>(mComponentCountY) * GetQuadsPerComponentSide();
    }

    const Engine::FLandscapeHeightmapSource* ALandscape::ResolveHeightmapSource(Asset::FAssetManager* Assets) {
        if (Assets != nullptr && !mHeightmapPath.empty() && mHeightmapSource == nullptr && mHeightmapError.empty()) {
            mHeightmapSource = Engine::FLandscapeHeightmapSource::Load(*Assets, mHeightmapPath, mHeightmapError);
            if (mHeightmapSource == nullptr) {
                mHeightmapError = "Could not use Height Map '" + mHeightmapPath + "': " + mHeightmapError;
                MACAW_LOG(LogLandscape, Warning, "{}", mHeightmapError);
            }
        }

        return mHeightmapSource.get();
    }

    void ALandscape::OnActorTransformChanged(const FTransform& PreviousTransform) {
        const FTransform CurrentTransform{ GetActorTransform() };

        if (mSynchronizingProxies || PreviousTransform.Equals(CurrentTransform, 0.0f)) {
            return;
        }

        const auto Proxies{ GetStreamingProxies() };

        if (Proxies.empty()) {
            return;
        }

        Core::TArray<const Engine::AActor*> AttachAncestors{};
        const Engine::USceneComponent* Parent{ GetRootComponent()->GetAttachParent() };

        while (Parent != nullptr) {
            const Engine::AActor* Owner{ Parent->GetOwner() };
            const Engine::USceneComponent* Root{ Owner != nullptr ? Owner->GetRootComponent() : nullptr };
            AttachAncestors.push_back(Owner);
            Parent = Root != nullptr ? Root->GetAttachParent() : nullptr;
        }

        mSynchronizingProxies = true;

        for (const auto& ProxyRef : Proxies) {
            auto* Proxy{ ProxyRef.Get() };
            const Engine::USceneComponent* Root{ Proxy != nullptr ? Proxy->GetRootComponent() : nullptr };

            if (Root == nullptr || Root->GetAttachParent() != nullptr || std::find(AttachAncestors.begin(), AttachAncestors.end(), Proxy) != AttachAncestors.end()) {
                continue;
            }

            const FTransform ProxyTransform{ Root->GetTransform() };
            Proxy->SetActorTransform(ProxyTransform.Equals(PreviousTransform, 0.0f) ? CurrentTransform : ProxyTransform.GetRelativeTransform(PreviousTransform) * CurrentTransform);
        }

        mSynchronizingProxies = false;
    }

    bool ALandscape::InitializeStreamingProxy(Engine::ALandscapeStreamingProxy& Proxy, Int32 StartX, Int32 StartY, Int32 SizeX, Int32 SizeY, const Core::TArray<Engine::FLandscapeSection>& Sections) {
        const Uint32 QuadsPerSide{static_cast<Uint32>(GetQuadsPerComponentSide())};

        if (!Proxy.SetRegionStart(StartX, StartY) || !Proxy.SetRegionSizeX(SizeX) || !Proxy.SetRegionSizeY(SizeY) || !Proxy.SetActorTransform(GetActorTransform()) || !Proxy.OffsetOrigin(StartX, StartY, QuadsPerSide)) {
            return false;
        }

        Proxy.mHeightmapQuadsX = GetSizeXInQuads();
        Proxy.mHeightmapQuadsY = GetSizeYInQuads();
        Proxy.mFlipHeightmapY = mFlipHeightmapY;
        Proxy.mSetCollisionTessFlag = mSetCollisionTessFlag;
        Proxy.SetLandscapeActor(CoreUObject::MakeObjectRef(this));

        for (Int32 Y{ StartY }; Y < StartY + SizeY; ++Y) {
            for (Int32 X{ StartX }; X < StartX + SizeX; ++X) {
                auto Component{ CoreUObject::NewObject<Engine::ULandscapeComponent>() };
                Component->SetSections(Sections);
                Component->SetQuadsPerSide(QuadsPerSide);

                auto* Tile{Component.get()};
                if (!Component->SetName("LandscapeComponent_" + std::to_string(X) + "_" + std::to_string(Y)) || !Component->SetTileX(X) || !Component->SetTileY(Y) || !Proxy.AddComponent(std::move(Component)) || !Tile->ShouldCreateRenderState() || !Proxy.CreateCollisionComponent(*Tile)) {
                    return false;
                }
            }
        }

        return true;
    }

    Uint64 ALandscape::GetQuadsPerComponentSide() const {
        const Uint64 SectionsPerSide{ mSectionsPerComponent == Engine::ELandscapeSectionsPerComponent::Four ? 2u : 1u };

        return static_cast<Uint64>(mQuadsPerSection) * SectionsPerSide;
    }

}
