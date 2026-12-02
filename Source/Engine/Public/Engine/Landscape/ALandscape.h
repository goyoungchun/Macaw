/**
 * @file
 * @brief 지형 구성과 스트리밍 프록시 생성을 담당하는 루트 액터를 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/FName.h"
#include "CoreUObject/TObjectRef.h"
#include "CoreUObject/Reflection/TNativeEnum.h"
#include "Engine/Landscape/ALandscapeProxy.h"
#include "Engine/Landscape/ALandscapeStreamingProxy.h"
#include <span>

#include "ALandscape.generated.h"

namespace Asset {
    class FAssetManager;
}

namespace Engine {
    class FLandscapeHeightmapSource;
    class FLandscapeSplatMapSource;

    USTRUCT()
    struct FLandscapeHeightEditBlock {
        GENERATED_BODY()

    private:
        friend class ALandscape;

        UPROPERTY(Serialize)
        Int32 mX{};

        UPROPERTY(Serialize)
        Int32 mY{};

        UPROPERTY(Serialize)
        Core::TArray<float> mDeltas{};
    };


    /** @brief 컴포넌트 안의 섹션 배치를 지정합니다. */
    UENUM()
    enum class ELandscapeSectionsPerComponent : Uint8 {
        One = 1, ///< 단일 섹션을 사용합니다.
        Four = 4 ///< 섹션 네 개를 2×2 격자로 배치합니다.
    };

    /** @brief 지형 전체의 치수와 높이맵 원본을 보관하고 스트리밍 영역을 구성하는 루트 액터입니다. */
    UCLASS()
    class ALandscape final : public Engine::ALandscapeProxy {
        GENERATED_BODY()

    public:
        /**
         * @brief 현재 월드에 등록된 유효한 스트리밍 프록시를 조회합니다.
         * @return 삭제 대기 중인 프록시를 제외한 비소유 객체 참조 목록입니다.
         */
        Core::TArray<CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy>> GetStreamingProxies() const;
        /**
         * @brief 현재 설정으로 스트리밍 프록시와 지형 타일을 다시 생성합니다.
         * @param[out] Error 실패 원인을 받는 문자열입니다. 호출 시 먼저 비웁니다.
         * @return 정지 상태의 월드에서 모든 영역을 생성하고 기존 프록시를 교체했으면 true입니다.
         */
        bool BuildLandscape(Core::FString& Error);

        bool SculptHeight(const Engine::ULandscapeComponent& HitTile, std::span<const FVector2> Centers, float Radius, float Falloff, float Amount);
        void FinishSculptHeight();
        /**
         * @brief 높이맵 경로를 저장하고 이전 로드 결과와 오류를 비웁니다.
         * @param[in] Path 프로젝트 텍스처 경로입니다. 비우면 평평한 지형을 사용합니다.
         */
        void SetHeightmapPath(Core::FString Path);

        const Core::FString& GetLandscapeMaterialPath() const;
        const Core::FString& GetSplatMapPath() const;
        /** @brief 원본 SplatMap의 R, G, B, A 순서로 연결할 레이어 이름을 반환합니다. */
        Core::TStaticArray<Core::FName, 4> GetSplatLayerNamesByChannel() const;

        /** @brief 다음 빌드에서 전체 높이맵의 Y축을 뒤집을지 지정합니다. */
        void SetFlipHeightmapY(bool Flip);
        /** @brief 다음 빌드에서 PhysX 충돌 쿼드의 대각선을 지정합니다. */
        void SetCollisionTessFlag(bool Set);

        /**
         * @brief 지형 전체의 X축 타일 수를 조회합니다.
         * @return X축 컴포넌트 수입니다.
         */
        Int32 GetComponentCountX() const;
        /**
         * @brief 다음 빌드에 사용할 X축 컴포넌트 수를 지정합니다.
         * @param[in] Count X축 타일 수입니다.
         * @return 양수여서 설정했으면 true입니다.
         */
        bool SetComponentCountX(Int32 Count);
        /**
         * @brief 지형 전체의 Y축 타일 수를 조회합니다.
         * @return Y축 컴포넌트 수입니다.
         */
        Int32 GetComponentCountY() const;
        /**
         * @brief 다음 빌드에 사용할 Y축 컴포넌트 수를 지정합니다.
         * @param[in] Count Y축 타일 수입니다.
         * @return 양수여서 설정했으면 true입니다.
         */
        bool SetComponentCountY(Int32 Count);
        /**
         * @brief 스트리밍 영역 한 변의 설정 크기를 조회합니다.
         * @return 컴포넌트 단위의 한 변 길이입니다.
         */
        Int32 GetProxySizeInComponents() const;
        /**
         * @brief 다음 빌드에서 프록시 하나에 배치할 컴포넌트 수의 변 길이를 지정합니다.
         * @param[in] Size 스트리밍 영역 한 변의 타일 수입니다.
         * @return 양수여서 설정했으면 true입니다.
         */
        bool SetProxySizeInComponents(Int32 Size);

        /**
         * @brief 현재 컴포넌트 섹션 배치를 조회합니다.
         * @return 1×1 또는 2×2 배치입니다.
         */
        Engine::ELandscapeSectionsPerComponent GetSectionsPerComponent() const;
        /**
         * @brief 다음 빌드에 사용할 컴포넌트 내부 섹션 배치를 설정합니다.
         * @param[in] Sections 지원하는 섹션 배치입니다.
         * @return 1×1 또는 2×2 배치를 수락했으면 true입니다.
         */
        bool SetSectionsPerComponent(Engine::ELandscapeSectionsPerComponent Sections);
        /**
         * @brief 섹션 한 변의 쿼드 수를 조회합니다.
         * @return 섹션 격자의 한 변 길이입니다.
         */
        Int32 GetQuadsPerSection() const;
        /**
         * @brief 다음 빌드에서 사용할 섹션의 격자 해상도를 설정합니다.
         * @param[in] Quads 한 변의 쿼드 수입니다.
         * @return 0보다 크고 쿼드 수에 1을 더한 값이 2의 거듭제곱이면 true입니다.
         */
        bool SetQuadsPerSection(Int32 Quads);

        /**
         * @brief 현재 설정으로 지형의 X축 해상도를 계산합니다.
         * @return 지형 전체의 X축 쿼드 수입니다.
         */
        Uint64 GetSizeXInQuads() const;
        /**
         * @brief 현재 설정으로 지형의 Y축 해상도를 계산합니다.
         * @return 지형 전체의 Y축 쿼드 수입니다.
         */
        Uint64 GetSizeYInQuads() const;

    private:
        friend class ALandscapeProxy; ///< 프록시가 타일을 베이크할 때 루트의 높이맵 원본을 조회할 수 있게 합니다.

        struct FSplatData {
            std::shared_ptr<Engine::FLandscapeSplatMapSource> mSource{};
            CoreUObject::TObjectRef<Asset::UMaterial> mMaterial{};
            Core::TStaticArray<Uint32, LandscapeWeightmapChannelCount> mChannelsByMaterialLayer{};
            bool mResolved{};
        };

        const Engine::FLandscapeHeightEditBlock* FindHeightEditBlock(Int32 X, Int32 Y) const;
        Engine::FLandscapeHeightEditBlock& AddHeightEditBlock(Int32 X, Int32 Y);
        float SampleHeight(const Engine::FLandscapeHeightmapSource* Source, std::int64_t X, std::int64_t Y, Uint64 QuadsX, Uint64 QuadsY, bool FlipY) const;
        Engine::FLandscapeHeightEncoding GetSculptHeightEncoding(const Engine::FLandscapeHeightmapSource* Source) const;
        void RefreshSculptHeight(const Engine::FLandscapeHeightmapSource* Source, Int32 MinX, Int32 MinY, Int32 MaxX, Int32 MaxY);

        void ResolveSplatData(Asset::FAssetManager& Assets);
        Engine::FLandscapeWeightmapData BakeComponentWeightmap(Asset::FAssetManager& Assets, Uint32 TileX, Uint32 TileY, Uint32 Quads, Uint64 TotalQuadsX, Uint64 TotalQuadsY);

        /**
         * @brief 높이맵이 필요할 때 원본을 읽고 성공 또는 실패 결과를 캐시합니다.
         * @param[in] Assets 높이맵 텍스처를 읽을 에셋 관리자입니다.
         * @return 루트 액터가 보관하는 원본의 비소유 주소입니다. 원본이 없으면 nullptr입니다.
         */
        const Engine::FLandscapeHeightmapSource* ResolveHeightmapSource(Asset::FAssetManager* Assets);
        /**
         * @brief 이전 변환을 기준으로 부착되지 않은 스트리밍 프록시들의 월드 변환을 동기화합니다.
         * @param[in] PreviousTransform 변경되기 전 루트 액터의 월드 변환입니다.
         */
        void OnActorTransformChanged(const FTransform& PreviousTransform) override;
        /**
         * @brief 프록시 원점과 높이맵 범위를 지정하고 영역 안에 지형 타일을 생성합니다.
         * @param[in,out] Proxy 초기화할 스트리밍 프록시입니다.
         * @param[in] StartX 전체 지형에서 영역이 시작하는 X 타일 좌표입니다.
         * @param[in] StartY 전체 지형에서 영역이 시작하는 Y 타일 좌표입니다.
         * @param[in] SizeX 영역의 X축 타일 수입니다.
         * @param[in] SizeY 영역의 Y축 타일 수입니다.
         * @param[in] Sections 각 타일에 적용할 섹션 배치입니다.
         * @return 모든 타일이 추가되어 렌더 상태를 생성할 수 있으면 true입니다.
         */
        bool InitializeStreamingProxy(Engine::ALandscapeStreamingProxy& Proxy, Int32 StartX, Int32 StartY, Int32 SizeX, Int32 SizeY, const Core::TArray<Engine::FLandscapeSection>& Sections);
        /**
         * @brief 한 변의 섹션 수와 섹션 해상도로 타일의 해상도를 계산합니다.
         * @return 컴포넌트 한 변의 쿼드 수입니다.
         */
        Uint64 GetQuadsPerComponentSide() const;

    private:
        bool mSynchronizingProxies{}; ///< 프록시 변환 동기화 중 재진입을 방지합니다.
        std::shared_ptr<Engine::FLandscapeHeightmapSource> mHeightmapSource{}; ///< 로드한 높이맵의 CPU 샘플을 공유 소유합니다.
        Core::FString mHeightmapError{}; ///< 캐시된 높이맵 로드 실패 메시지입니다.
        FSplatData mSplatData{}; ///< 같은 지형의 컴포넌트가 공유하는 원본 및 레이어 배치입니다.

        UPROPERTY(Serialize)
        Core::FString mHeightmapPath{}; ///< 높이맵 원본 텍스처의 경로입니다.

        UPROPERTY(Serialize)
        Core::TArray<Engine::FLandscapeHeightEditBlock> mHeightEdits{};

        UPROPERTY(Edit, Serialize, Category = "Landscape Splat", Name = "Landscape Material", Meta = (AssetType = "Material"))
        Core::FString mLandscapeMaterialPath{};

        UPROPERTY(Edit, Serialize, Category = "Landscape Splat", Name = "Splat Map", Meta = (AssetType = "Texture"))
        Core::FString mSplatMapPath{};

        UPROPERTY(Edit, Serialize, Category = "Landscape Splat", Name = "R Layer")
        Core::FString mSplatLayerR{"Grass"};

        UPROPERTY(Edit, Serialize, Category = "Landscape Splat", Name = "G Layer")
        Core::FString mSplatLayerG{"Dirt"};

        UPROPERTY(Edit, Serialize, Category = "Landscape Splat", Name = "B Layer")
        Core::FString mSplatLayerB{"Rock"};

        UPROPERTY(Edit, Serialize, Category = "Landscape Splat", Name = "A Layer")
        Core::FString mSplatLayerA{"Sand"}; ///< A 채널은 네 번째 레이어의 가중치입니다.

        UPROPERTY(Edit, Serialize, Category = "Landscape", Getter = GetComponentCountX, Setter = SetComponentCountX)
        Int32 mComponentCountX{ 8 }; ///< 지형을 구성할 X축 타일 수입니다.

        UPROPERTY(Edit, Serialize, Category = "Landscape", Getter = GetComponentCountY, Setter = SetComponentCountY)
        Int32 mComponentCountY{ 8 }; ///< 지형을 구성할 Y축 타일 수입니다.

        UPROPERTY(Edit, Serialize, Category = "Landscape", Getter = GetProxySizeInComponents, Setter = SetProxySizeInComponents)
        Int32 mProxySizeInComponents{ 2 }; ///< 일반 스트리밍 영역 한 변의 타일 수입니다. 경계 영역은 이보다 작을 수 있습니다.

        UPROPERTY(Edit, Serialize, Category = "Landscape", Getter = GetSectionsPerComponent, Setter = SetSectionsPerComponent)
        Engine::ELandscapeSectionsPerComponent mSectionsPerComponent{ Engine::ELandscapeSectionsPerComponent::One }; ///< 타일 안의 섹션 배치입니다.

        UPROPERTY(Edit, Serialize, Category = "Landscape", Getter = GetQuadsPerSection, Setter = SetQuadsPerSection)
        Int32 mQuadsPerSection{ 63 }; ///< 섹션 한 변의 쿼드 수입니다.
    };

}
