/**
 * @file ULandscapeComponent.cpp
 * @brief 높이맵을 지형 청크 메시로 만들고 렌더 장면에 등록합니다.
 * @ingroup Engine
 */

#include "Engine/Component/ULandscapeComponent.h"
#include "Asset/FAssetManager.h"
#include "Asset/UStaticMesh.h"
#include "Asset/UTexture2D.h"
#include "Core/Base/ErrorHandler.h"
#include "Core/FilePath.h"
#include "Core/Literals/UnitLiterals.h"
#include "Core/Math.h"
#include "Core/Math/FMatrix.h"
#include "Core/Math/FRay.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "Engine/FSceneInterface.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

using namespace Core::Literals;

namespace Engine {
    namespace {
        // 편집할 때 한 프레임에 생성하는 격자 선 수에 상한을 둡니다.
        constexpr Int32 MaxComponentCount{256};
        // 각 청크의 CPU 데이터와 GPU 버퍼가 동시에 상주하는 지형의 크기입니다.
        constexpr Int32 MaxTerrainQuads{1024 * 1024};
        constexpr Int32 MaxTerrainChunks{4096};
        constexpr float CellSize{(1_m).GetBase()};
        constexpr float HeightRange{(10_m).GetBase()};

        float ReadSample(const Asset::UTexture2D& HeightMap, Uint32 X, Uint32 Y) {
            const auto Index{static_cast<std::size_t>(Y) * HeightMap.GetSizeX() + X};
            float Sample{};
            std::memcpy(&Sample, HeightMap.GetPixels().data() + Index * sizeof(float), sizeof(float));
            return Sample;
        }

        // 텍셀 중심을 양 끝으로 매핑하고 LandscapeHeight.hlsli와 같은 네 샘플을 보간합니다.
        float SampleHeight(const Asset::UTexture2D& HeightMap, const FVector2& UV) {
            const Uint32 MaxX{HeightMap.GetSizeX() - 1};
            const Uint32 MaxY{HeightMap.GetSizeY() - 1};
            const float X{std::clamp(UV.x, 0.0f, 1.0f) * MaxX};
            const float Y{std::clamp(UV.y, 0.0f, 1.0f) * MaxY};
            const Uint32 X0{static_cast<Uint32>(X)};
            const Uint32 Y0{static_cast<Uint32>(Y)};
            const Uint32 X1{std::min(X0 + 1, MaxX)};
            const Uint32 Y1{std::min(Y0 + 1, MaxY)};
            const float Top{std::lerp(ReadSample(HeightMap, X0, Y0), ReadSample(HeightMap, X1, Y0), X - X0)};
            const float Bottom{std::lerp(ReadSample(HeightMap, X0, Y1), ReadSample(HeightMap, X1, Y1), X - X0)};
            return std::lerp(Top, Bottom, Y - Y0) * HeightRange;
        }

        FBox CalcChunkBounds(const Asset::UTexture2D& HeightMap, Int32 X, Int32 Y, Int32 Quads, const FVector2& UVScale) {
            const FVector2 TexelSpan{static_cast<float>(HeightMap.GetSizeX() - 1), static_cast<float>(HeightMap.GetSizeY() - 1)};
            const FVector2 Start{FVector2{static_cast<float>(X), static_cast<float>(Y)} * UVScale * TexelSpan};
            const FVector2 End{FVector2{static_cast<float>(X + Quads), static_cast<float>(Y + Quads)} * UVScale * TexelSpan};
            const Uint32 MinX{static_cast<Uint32>(Start.x)};
            const Uint32 MinY{static_cast<Uint32>(Start.y)};
            // 셰이더의 보간에 사용되는 인접 텍셀까지 포함해 변형 후의 정점을 보수적으로 감쌉니다.
            const Uint32 MaxX{std::min(static_cast<Uint32>(End.x) + 1, HeightMap.GetSizeX() - 1)};
            const Uint32 MaxY{std::min(static_cast<Uint32>(End.y) + 1, HeightMap.GetSizeY() - 1)};
            float MinHeight{1.0f};
            float MaxHeight{};
            for (Uint32 V{MinY}; V <= MaxY; ++V) {
                for (Uint32 U{MinX}; U <= MaxX; ++U) {
                    const float Sample{ReadSample(HeightMap, U, V)};
                    MinHeight = std::min(MinHeight, Sample);
                    MaxHeight = std::max(MaxHeight, Sample);
                }
            }

            return {{X * CellSize, Y * CellSize, MinHeight * HeightRange}, {(X + Quads) * CellSize, (Y + Quads) * CellSize, MaxHeight * HeightRange}};
        }

        Asset::FMeshData BuildFlatGrid(Int32 Quads) {
            Asset::FMeshData Mesh{};
            const Int32 VerticesPerSide{Quads + 1};
            const Int32 VertexCount{VerticesPerSide * VerticesPerSide};
            auto& Positions{Mesh.GetPositions()};
            auto& UVs{Mesh.GetUVChannels().emplace_back()};
            auto& Indices{Mesh.GetIndices()};
            Positions.reserve(VertexCount);
            UVs.reserve(VertexCount);
            Indices.reserve(Quads * Quads * 6);

            for (Int32 Y{}; Y <= Quads; ++Y) {
                for (Int32 X{}; X <= Quads; ++X) {
                    Positions.emplace_back(X * CellSize, Y * CellSize, 0.0f);
                    UVs.emplace_back(static_cast<float>(X), static_cast<float>(Y));
                }
            }

            for (Int32 Y{}; Y < Quads; ++Y) {
                for (Int32 X{}; X < Quads; ++X) {
                    const Uint32 A{static_cast<Uint32>(Y * VerticesPerSide + X)};
                    const Uint32 B{A + 1};
                    const Uint32 D{A + VerticesPerSide};
                    const Uint32 C{D + 1};
                    Indices.insert(Indices.end(), {A, B, C, A, C, D});
                }
            }

            return Mesh;
        }
    }

    ULandscapeComponent::ULandscapeComponent() = default;

    ULandscapeComponent::~ULandscapeComponent() {
        UnregisterComponent();
    }

    template <typename T>
    bool ULandscapeComponent::SetGridValue(T& Field, T Value) {
        if (Field == Value) {
            return true;
        }

        const T Previous{std::exchange(Field, Value)};
        if (!RebuildTerrain(mHeightMapPath, mHeightTexture == nullptr && !mHeightMapPath.empty())) {
            Field = Previous;
            return false;
        }

        return true;
    }

    Engine::ELandscapeSectionSize ULandscapeComponent::GetSectionSize() const {
        return mSectionSize;
    }

    bool ULandscapeComponent::SetSectionSize(Engine::ELandscapeSectionSize Size) {
        return (Size == ELandscapeSectionSize::Quads7x7 || Size == ELandscapeSectionSize::Quads15x15) && SetGridValue(mSectionSize, Size);
    }

    Engine::ELandscapeSectionsPerComponent ULandscapeComponent::GetSectionsPerComponent() const {
        return mSectionsPerComponent;
    }

    bool ULandscapeComponent::SetSectionsPerComponent(Engine::ELandscapeSectionsPerComponent Sections) {
        return (Sections == ELandscapeSectionsPerComponent::Sections1x1 || Sections == ELandscapeSectionsPerComponent::Sections2x2) && SetGridValue(mSectionsPerComponent, Sections);
    }

    Int32 ULandscapeComponent::GetComponentCountX() const {
        return mComponentCountX;
    }

    bool ULandscapeComponent::SetComponentCountX(Int32 Count) {
        return Count >= 1 && Count <= MaxComponentCount && SetGridValue(mComponentCountX, Count);
    }

    Int32 ULandscapeComponent::GetComponentCountY() const {
        return mComponentCountY;
    }

    bool ULandscapeComponent::SetComponentCountY(Int32 Count) {
        return Count >= 1 && Count <= MaxComponentCount && SetGridValue(mComponentCountY, Count);
    }

    Int32 ULandscapeComponent::GetComponentSizeQuads() const {
        return static_cast<Int32>(mSectionSize) * static_cast<Int32>(mSectionsPerComponent);
    }

    const Core::FString& ULandscapeComponent::GetHeightMapPath() const {
        return mHeightMapPath;
    }

    bool ULandscapeComponent::SetHeightMapPath(const Core::FString& Path) {
        if (Path.find('\0') != Core::FString::npos || (!Path.empty() && Core::FilePath::GetContentMount(Core::FilePath::FromUtf8(Path)) == Core::FilePath::EContentMount::Invalid)) {
            return false;
        }

        if (!RebuildTerrain(Path, true)) {
            return false;
        }

        mHeightMapPath = Path;
        return true;
    }

    bool ULandscapeComponent::RebuildTerrain(const Core::FString& Path, bool ReloadHeightMap) {
        const Int32 ChunkQuads{GetComponentSizeQuads()};
        const Int32 QuadsX{ChunkQuads * mComponentCountX};
        const Int32 QuadsY{ChunkQuads * mComponentCountY};
        const Int32 ChunkCount{mComponentCountX * mComponentCountY};
        auto* Assets{GetWorld() != nullptr ? GetWorld()->GetAssets() : nullptr};
        if (!Path.empty() && (QuadsX * QuadsY > MaxTerrainQuads || ChunkCount > MaxTerrainChunks)) {
            Core::ErrorHandler::Report("Landscape", "Terrain exceeds the limit of 1,048,576 quads or 4,096 chunks", Core::ErrorHandler::EErrorLevel::Warning);
            return false;
        }

        std::unique_ptr<Asset::UTexture2D> NewHeightTexture{};
        if (ReloadHeightMap && !Path.empty() && Assets != nullptr) {
            Core::FString Error{};
            const auto* Texture{Assets->LoadTexture(Core::FilePath::FromUtf8(Path), Error)};
            Core::TArray<float> Samples{};
            if (Texture == nullptr || !Texture->ReadRedChannel(Samples)) {
                Core::ErrorHandler::Report("Landscape", "Cannot read height map '" + Path + "': " + (Error.empty() ? "No readable CPU pixels" : Error), Core::ErrorHandler::EErrorLevel::Warning);
                return false;
            }

            for (float& Sample : Samples) {
                Sample = std::isfinite(Sample) ? std::clamp(Sample, 0.0f, 1.0f) : 0.0f;
            }

            Core::TArray<Uint8> Pixels(Samples.size() * sizeof(float));
            std::memcpy(Pixels.data(), Samples.data(), Pixels.size());
            NewHeightTexture = CoreUObject::NewObject<Asset::UTexture2D>();
            if (!NewHeightTexture->SetPixels(Texture->GetSizeX(), Texture->GetSizeY(), Asset::ETextureFormat::R32Float, std::move(Pixels))) {
                return false;
            }
        }

        const auto* HeightTexture{ReloadHeightMap ? NewHeightTexture.get() : mHeightTexture.get()};
        std::unique_ptr<Asset::UStaticMesh> NewMesh{};
        Core::TArray<FTerrainChunk> Chunks{};
        FBox TerrainBounds{};

        if (HeightTexture != nullptr) {
            const auto VertexCount{static_cast<std::size_t>((ChunkQuads + 1) * (ChunkQuads + 1))};
            if (mTerrainMesh == nullptr || mTerrainMesh->GetMeshData().GetPositions().size() != VertexCount) {
                NewMesh = CoreUObject::NewObject<Asset::UStaticMesh>();
                if (!NewMesh->SetMeshData(BuildFlatGrid(ChunkQuads))) {
                    return false;
                }
            }

            const FVector2 UVScale{1.0f / QuadsX, 1.0f / QuadsY};
            Chunks.reserve(ChunkCount);
            for (Int32 Y{}; Y < mComponentCountY; ++Y) {
                for (Int32 X{}; X < mComponentCountX; ++X) {
                    const FBox Bounds{CalcChunkBounds(*HeightTexture, X * ChunkQuads, Y * ChunkQuads, ChunkQuads, UVScale)};
                    TerrainBounds = Chunks.empty() ? Bounds : FBox{TerrainBounds.mMinimum.Min(Bounds.mMinimum), TerrainBounds.mMaximum.Max(Bounds.mMaximum)};
                    Chunks.push_back({Core::FGuid{}, Bounds});
                }
            }
        }

        RemoveTerrainPrimitives();
        if (NewMesh != nullptr) {
            mTerrainMesh = std::move(NewMesh);
        }
        if (ReloadHeightMap) {
            mHeightTexture = std::move(NewHeightTexture);
        }
        mTerrainChunks = std::move(Chunks);
        mTerrainBounds = TerrainBounds;
        SynchronizeTerrain();
        return true;
    }

    void ULandscapeComponent::OnRegister() {
        ResolveHeightMap();
    }

    void ULandscapeComponent::ResolveHeightMap() {
        if (!RebuildTerrain(mHeightMapPath, true)) {
            RemoveTerrainPrimitives();
            mTerrainChunks.clear();
            mHeightTexture.reset();
        }
    }

    void ULandscapeComponent::OnOwnerVisibilityChanged() {
        SynchronizeTerrain();
    }

    void ULandscapeComponent::SynchronizeTerrain() {
        if (!IsOwnerVisible()) {
            RemoveTerrainPrimitives();
            return;
        }

        const FMatrix World{GetWorldMatrix()};
        if (auto* Scene{GetWorld() != nullptr ? GetWorld()->GetScene() : nullptr}) {
            const Int32 ChunkQuads{GetComponentSizeQuads()};
            const FVector2 UVScale{1.0f / (ChunkQuads * mComponentCountX), 1.0f / (ChunkQuads * mComponentCountY)};
            for (const auto& Chunk : mTerrainChunks) {
                const FVector2 Origin{Chunk.mBounds.mMinimum.x, Chunk.mBounds.mMinimum.y};
                Engine::FPrimitiveSceneProxy Proxy{Chunk.mId, Engine::EPrimitiveType::Plane, World, Chunk.mBounds.Transformed(World), mTerrainMesh.get()};
                Proxy.mUVScale = UVScale;
                Proxy.mUVOffset = Origin / CellSize * UVScale;
                Proxy.mLandscape = Engine::FLandscapeRenderData{mHeightTexture.get(), HeightRange, CellSize};
                Scene->AddPrimitive(Proxy);
            }
        }
    }

    bool ULandscapeComponent::SetTransform(const FTransform& Transform) {
        if (!Engine::USceneComponent::SetTransform(Transform)) {
            return false;
        }

        const FMatrix World{GetWorldMatrix()};
        if (auto* Scene{GetWorld() != nullptr ? GetWorld()->GetScene() : nullptr}) {
            for (const auto& Chunk : mTerrainChunks) {
                Scene->UpdatePrimitiveTransform(Chunk.mId, World, Chunk.mBounds.Transformed(World));
            }
        }

        return true;
    }

    void ULandscapeComponent::RemoveTerrainPrimitives() {
        if (auto* Scene{GetWorld() != nullptr ? GetWorld()->GetScene() : nullptr}) {
            for (const auto& Chunk : mTerrainChunks) {
                Scene->RemovePrimitive(Chunk.mId);
            }
        }
    }

    void ULandscapeComponent::UnregisterComponent() {
        RemoveTerrainPrimitives();
        mTerrainChunks.clear();
        mHeightTexture.reset();
        mTerrainMesh.reset();
        Engine::USceneComponent::UnregisterComponent();
    }

    FBox ULandscapeComponent::GetLocalBounds() const {
        if (!mTerrainChunks.empty()) {
            return mTerrainBounds;
        }

        const Int32 ChunkQuads{GetComponentSizeQuads()};
        return {{}, {ChunkQuads * mComponentCountX * CellSize, ChunkQuads * mComponentCountY * CellSize, 0.0f}};
    }

    FBox ULandscapeComponent::GetWorldBounds() const {
        return GetLocalBounds().Transformed(GetWorldMatrix());
    }

    bool ULandscapeComponent::Raycast(const FRay& Ray, float& Distance) const {
        const FMatrix World{GetWorldMatrix()};
        const FBox LocalBounds{GetLocalBounds()};
        if (!LocalBounds.Transformed(World).Intersects(Ray, Distance)) {
            return false;
        }

        if (!mTerrainChunks.empty()) {
            FMatrix Inverse{};
            if (!World.TryInverse(Inverse)) {
                return false;
            }

            const FRay LocalRay{Inverse.TransformPosition(Ray.mOrigin), Inverse.TransformVector(Ray.mDirection)};
            const Int32 ChunkQuads{GetComponentSizeQuads()};
            const FVector2 UVScale{1.0f / (ChunkQuads * mComponentCountX), 1.0f / (ChunkQuads * mComponentCountY)};
            const auto& Grid{mTerrainMesh->GetMeshData()};
            const auto& Indices{Grid.GetIndices()};
            Core::TArray<FVector> Positions{};
            bool Found{};
            for (const auto& Chunk : mTerrainChunks) {
                if (!Chunk.mBounds.Intersects(LocalRay, Distance)) {
                    continue;
                }

                const FVector Origin{Chunk.mBounds.mMinimum.x, Chunk.mBounds.mMinimum.y, 0.0f};
                Positions.clear();
                Positions.reserve(Grid.GetPositions().size());
                for (const FVector& Point : Grid.GetPositions()) {
                    FVector Position{Point + Origin};
                    const FVector2 UV{FVector2{Position.x, Position.y} / CellSize * UVScale};
                    Position.z = SampleHeight(*mHeightTexture, UV);
                    Positions.push_back(Position);
                }

                for (Index_t Index{}; Index < Indices.size(); Index += 3) {
                    float HitDistance{};
                    if (Core::Math::IntersectTriangle(LocalRay, Positions[Indices[Index]], Positions[Indices[Index + 1]], Positions[Indices[Index + 2]], HitDistance) && HitDistance < Distance) {
                        Distance = HitDistance;
                        Found = true;
                    }
                }
            }

            return Found;
        }

        const FVector A{World.TransformPosition({})};
        const FVector B{World.TransformPosition({LocalBounds.mMaximum.x, 0.0f, 0.0f})};
        const FVector C{World.TransformPosition(LocalBounds.mMaximum)};
        const FVector D{World.TransformPosition({0.0f, LocalBounds.mMaximum.y, 0.0f})};
        float HitDistance{};
        if ((Core::Math::IntersectTriangle(Ray, A, B, C, HitDistance) || Core::Math::IntersectTriangle(Ray, A, C, D, HitDistance)) && HitDistance < Distance) {
            Distance = HitDistance;
            return true;
        }

        return false;
    }

    void ULandscapeComponent::DrawVisualization(Engine::FPrimitiveDrawInterface& Draw) const {
        if (!mTerrainChunks.empty()) {
            return;
        }

        const Int32 SectionQuads{static_cast<Int32>(mSectionSize)};
        const Int32 ComponentQuads{GetComponentSizeQuads()};
        const Int32 QuadsX{ComponentQuads * mComponentCountX};
        const Int32 QuadsY{ComponentQuads * mComponentCountY};
        const float Width{QuadsX * CellSize};
        const float Length{QuadsY * CellSize};
        const FMatrix World{GetWorldMatrix()};

        // 직선 한 개로 행이나 열을 그리고, 경계마다 해당하는 색을 한 번만 적용합니다.
        const auto DrawGridLines{[&](Int32 Step, Int32 SkipStep, const FVector& Color, float Thickness) {
            for (Int32 X{}; X <= QuadsX; X += Step) {
                if (SkipStep == 0 || X % SkipStep != 0) {
                    const float Offset{X * CellSize};
                    Draw.DrawLine(World.TransformPosition({Offset, 0.0f, 0.0f}), World.TransformPosition({Offset, Length, 0.0f}), Color, true, Thickness);
                }
            }

            for (Int32 Y{}; Y <= QuadsY; Y += Step) {
                if (SkipStep == 0 || Y % SkipStep != 0) {
                    const float Offset{Y * CellSize};
                    Draw.DrawLine(World.TransformPosition({0.0f, Offset, 0.0f}), World.TransformPosition({Width, Offset, 0.0f}), Color, true, Thickness);
                }
            }
        }};

        DrawGridLines(1, SectionQuads, {0.37f, 0.48f, 0.55f}, 1.0f);
        DrawGridLines(SectionQuads, ComponentQuads, {0.45f, 0.9f, 0.5f}, 1.5f);
        DrawGridLines(ComponentQuads, 0, {1.0f, 0.72f, 0.22f}, 2.5f);
    }
}
