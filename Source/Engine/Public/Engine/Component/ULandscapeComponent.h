/**
 * @file ULandscapeComponent.h
 * @brief HeightMap으로 지형 메시를 만들고 지형의 경계와 피킹을 제공합니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FBox.h"
#include "Core/Guid.h"
#include "Engine/Component/USceneComponent.h"

#include <memory>

#include "ULandscapeComponent.generated.h"

namespace Asset {
    class UStaticMesh;
    class UTexture2D;
}

namespace Engine {
    class FPrimitiveDrawInterface;

    UENUM()
    enum class ELandscapeSectionSize : Uint8 {
        Quads7x7 = 7,
        Quads15x15 = 15
    };

    UENUM()
    enum class ELandscapeSectionsPerComponent : Uint8 {
        Sections1x1 = 1,
        Sections2x2 = 2
    };

    UCLASS()
    class ULandscapeComponent final : public Engine::USceneComponent {
        GENERATED_BODY()

    public:
        ULandscapeComponent();
        ~ULandscapeComponent() override;

        Engine::ELandscapeSectionSize GetSectionSize() const;
        bool SetSectionSize(Engine::ELandscapeSectionSize Size);
        Engine::ELandscapeSectionsPerComponent GetSectionsPerComponent() const;
        bool SetSectionsPerComponent(Engine::ELandscapeSectionsPerComponent Sections);
        Int32 GetComponentCountX() const;
        bool SetComponentCountX(Int32 Count);
        Int32 GetComponentCountY() const;
        bool SetComponentCountY(Int32 Count);

        /** @brief 지형 청크 한 변의 쿼드 수를 반환합니다. */
        Int32 GetComponentSizeQuads() const;

        const Core::FString& GetHeightMapPath() const;
        bool SetHeightMapPath(const Core::FString& Path);
        bool SetTransform(const FTransform& Transform) override;
        void UnregisterComponent() override;

        FBox GetWorldBounds() const;

        /** @brief 월드 광선에 가장 가까운 지형 또는 평면 격자의 교차 거리를 기록합니다. */
        bool Raycast(const FRay& Ray, float& Distance) const;

        /** @brief 로컬 XY 평면의 셀, 섹션, 컴포넌트 경계를 월드 공간에 그립니다. */
        void DrawVisualization(Engine::FPrimitiveDrawInterface& Draw) const;

    private:
        friend class UWorld;

        void OnRegister() override;
        void OnOwnerVisibilityChanged() override;
        void ResolveHeightMap();
        void SynchronizeTerrain();
        void RemoveTerrainPrimitives();
        bool RebuildTerrain(const Core::FString& Path, bool ReloadHeightMap);
        FBox GetLocalBounds() const;

        template <typename T>
        bool SetGridValue(T& Field, T Value);

    private:
        UPROPERTY(Edit, Serialize, Category = "Landscape", Name = "Section Size", Getter = GetSectionSize, Setter = SetSectionSize)
        Engine::ELandscapeSectionSize mSectionSize{Engine::ELandscapeSectionSize::Quads7x7};

        UPROPERTY(Edit, Serialize, Category = "Landscape", Name = "Sections Per Component", Getter = GetSectionsPerComponent, Setter = SetSectionsPerComponent)
        Engine::ELandscapeSectionsPerComponent mSectionsPerComponent{Engine::ELandscapeSectionsPerComponent::Sections1x1};

        UPROPERTY(Edit, Serialize, Category = "Landscape", Name = "Component Count X", Getter = GetComponentCountX, Setter = SetComponentCountX)
        Int32 mComponentCountX{2};

        UPROPERTY(Edit, Serialize, Category = "Landscape", Name = "Component Count Y", Getter = GetComponentCountY, Setter = SetComponentCountY)
        Int32 mComponentCountY{2};

        UPROPERTY(Edit, Serialize, Category = "Landscape", Name = "Height Map", Getter = GetHeightMapPath, Setter = SetHeightMapPath, Meta = (AssetType = "Texture"))
        Core::FString mHeightMapPath{};

        struct FTerrainChunk {
            Core::FGuid mId{};
            FBox mBounds{};
        };

        std::unique_ptr<Asset::UStaticMesh> mTerrainMesh{};
        std::unique_ptr<Asset::UTexture2D> mHeightTexture{};
        Core::TArray<FTerrainChunk> mTerrainChunks{};
        FBox mTerrainBounds{};
    };
}
