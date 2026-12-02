
#pragma once

#include "CoreUObject/TObjectRef.h"
#include "Engine/Component/UPrimitiveComponent.h"

#include <memory>

#include "ULandscapeHeightfieldCollisionComponent.generated.h"

namespace Engine {

    class ALandscapeProxy;
    struct FLandscapeHeightmapRegion;
    class ULandscapeComponent;

    UCLASS()
    class ULandscapeHeightfieldCollisionComponent final : public Engine::UPrimitiveComponent {
        GENERATED_BODY()

    public:
        ULandscapeHeightfieldCollisionComponent();
        ~ULandscapeHeightfieldCollisionComponent() override;

    public:
        Engine::ULandscapeComponent* GetRenderComponent() const;
        const Engine::FLandscapeHeightmapRegion* GetHeightmapRegion() const;
        bool UsesCollisionTessFlag() const;

        Engine::EPrimitiveType GetPrimitiveType() const override;
        const Asset::FMeshData& GetMeshData() const override;
        FBox GetWorldBounds() const override;
        bool ShouldCreateRenderState() const override;
        const PhysicsRuntime::UBodySetup* GetBodySetup() const override;

    private:
        friend class ALandscapeProxy;
        friend class ULandscapeComponent;

        void OnRegister() override;
        void OnUnregister() override;
        void RefreshHeightfield();

    private:
        UPROPERTY(Serialize)
        CoreUObject::TObjectRef<Engine::ULandscapeComponent> mRenderComponent{};

        std::unique_ptr<PhysicsRuntime::UBodySetup> mBodySetup{};
    };

}
