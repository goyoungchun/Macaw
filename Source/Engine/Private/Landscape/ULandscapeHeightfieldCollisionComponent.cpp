#include "Engine/Landscape/ULandscapeHeightfieldCollisionComponent.h"

#include "Asset/FMeshData.h"
#include "Asset/UTexture2D.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/EPrimitiveType.h"
#include "Engine/Landscape/ALandscapeProxy.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "PhysicsRuntime/UBodySetup.h"

#include <utility>

namespace Engine {

    ULandscapeHeightfieldCollisionComponent::ULandscapeHeightfieldCollisionComponent() = default;

    ULandscapeHeightfieldCollisionComponent::~ULandscapeHeightfieldCollisionComponent() = default;

    Engine::ULandscapeComponent* ULandscapeHeightfieldCollisionComponent::GetRenderComponent() const {
        auto* Tile{mRenderComponent.Get()};

        return Tile != nullptr && Tile->GetOwner() == GetOwner() ? Tile : nullptr;
    }

    const Engine::FLandscapeHeightmapRegion* ULandscapeHeightfieldCollisionComponent::GetHeightmapRegion() const {
        const auto* Tile{GetRenderComponent()};

        return Tile != nullptr ? &Tile->GetHeightmapRegion() : nullptr;
    }

    bool ULandscapeHeightfieldCollisionComponent::UsesCollisionTessFlag() const {
        const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeProxy>(GetOwner())};

        return Proxy == nullptr || Proxy->mSetCollisionTessFlag;
    }

    Engine::EPrimitiveType ULandscapeHeightfieldCollisionComponent::GetPrimitiveType() const {
        return Engine::EPrimitiveType::Count;
    }

    const Asset::FMeshData& ULandscapeHeightfieldCollisionComponent::GetMeshData() const {
        static const Asset::FMeshData Empty{};
        return Empty;
    }

    FBox ULandscapeHeightfieldCollisionComponent::GetWorldBounds() const {
        const auto* Tile{GetRenderComponent()};

        return Tile != nullptr ? Tile->GetWorldBounds() : FBox{};
    }

    bool ULandscapeHeightfieldCollisionComponent::ShouldCreateRenderState() const {
        return false;
    }

    const PhysicsRuntime::UBodySetup* ULandscapeHeightfieldCollisionComponent::GetBodySetup() const {
        return mBodySetup.get();
    }

    void ULandscapeHeightfieldCollisionComponent::OnRegister() {
        auto* Proxy{CoreUObject::Cast<Engine::ALandscapeProxy>(GetOwner())};
        auto* Tile{GetRenderComponent()};

        if (Proxy == nullptr || Tile == nullptr || Tile->GetCollisionComponent() != nullptr) {
            return;
        }

        if ((GetAttachParent() != Tile && !SetAttachParent(Tile)) || !SetTransform(Tile->GetTransform())) {
            return;
        }

        Tile->mCollisionComponent = CoreUObject::MakeObjectRef(this);
        Proxy->RegisterCollisionComponent(*this);
        RefreshHeightfield();
    }

    void ULandscapeHeightfieldCollisionComponent::OnUnregister() {
        if (auto* Tile{GetRenderComponent()}; Tile != nullptr && Tile->GetCollisionComponent() == this) {
            Tile->mCollisionComponent = {};
        }

        if (auto* Proxy{CoreUObject::Cast<Engine::ALandscapeProxy>(GetOwner())}; Proxy != nullptr) {
            Proxy->UnregisterCollisionComponent(*this);
        }

        mBodySetup.reset();
    }

    void ULandscapeHeightfieldCollisionComponent::RefreshHeightfield() {
        DestroyPhysicsState();
        mBodySetup.reset();

        const auto* Tile{GetRenderComponent()};
        const auto* Region{Tile != nullptr ? &Tile->GetHeightmapRegion() : nullptr};
        const auto* Texture{Region != nullptr ? Region->mTexture.Get() : nullptr};
        if (Texture == nullptr || Region->mSamplesPerSide < 2) {
            return;
        }

        const Uint32 Side{Region->mSamplesPerSide};
        Core::TArray<std::uint16_t> Samples{};
        Samples.reserve(static_cast<Index_t>(Side) * Side);

        for (Uint32 Y{}; Y < Side; ++Y) {
            for (Uint32 X{}; X < Side; ++X) {
                Samples.push_back(Region->ReadPackedHeight(*Texture, X, Y));
            }
        }

        auto Setup{CoreUObject::NewObject<PhysicsRuntime::UBodySetup>()};
        if (Setup == nullptr) {
            return;
        }

        Setup->SetName(GetName() + "BodySetup");
        Setup->SetHeightField(std::move(Samples), Side, Engine::LandscapeQuadSize.GetBase(), Region->mHeightEncoding.mMinimum, Region->mHeightEncoding.mMaximum, UsesCollisionTessFlag(), Tile->mQuadHoleMasks);
        mBodySetup = std::move(Setup);
        CreatePhysicsState();
    }

}
