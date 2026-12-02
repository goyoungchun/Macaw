#include "Engine/Landscape/ALandscapeStreamingProxy.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/Landscape/ULandscapeSubsystem.h"
#include "Engine/UWorld.h"

namespace Engine {

    ALandscapeStreamingProxy::ALandscapeStreamingProxy() {
        SetEditorTransformLocked(true);
    }

    CoreUObject::TObjectRef<Engine::ALandscape> ALandscapeStreamingProxy::GetLandscapeActor() const {
        return mLandscapeActorRef;
    }

    void ALandscapeStreamingProxy::SetLandscapeActor(CoreUObject::TObjectRef<Engine::ALandscape> LandscapeActor) {
        Engine::UWorld* World{ GetWorld() };
        auto* Subsystem{ World != nullptr ? World->GetSubsystem<Engine::ULandscapeSubsystem>() : nullptr };

        if (Subsystem != nullptr) {
            Subsystem->UnregisterLandscapeProxy(*this);
        }

        const bool Changed{mLandscapeActorRef != LandscapeActor};
        mLandscapeActorRef = LandscapeActor;
        if (Changed && !mHeightmaps.empty()) {
            mHeightmaps.clear();

            for (const auto& TileRef : GetLandscapeComponents()) {
                if (auto* Tile{TileRef.Get()}; Tile != nullptr) {
                    Tile->UpdateTile();
                }
            }
        }

        if (Subsystem != nullptr && !IsPendingDestroy()) {
            Subsystem->RegisterLandscapeProxy(*this);
        }
    }

    CoreUObject::TObjectRef<Engine::AActor> ALandscapeStreamingProxy::GetSceneOutlinerParent() const {
        const auto LandscapeRef{GetLandscapeActor()};
        const Engine::ALandscape* Landscape{LandscapeRef.Get()};

        if (Landscape != nullptr && Landscape->GetWorld() == GetWorld() && !Landscape->IsPendingDestroy()) {
            return LandscapeRef;
        }

        return Engine::ALandscapeProxy::GetSceneOutlinerParent();
    }

    Int32 ALandscapeStreamingProxy::GetRegionStartX() const {
        return mRegionStartX;
    }

    bool ALandscapeStreamingProxy::SetRegionStartX(Int32 X) {
        return SetRegionStart(X, mRegionStartY);
    }

    Int32 ALandscapeStreamingProxy::GetRegionStartY() const {
        return mRegionStartY;
    }

    bool ALandscapeStreamingProxy::SetRegionStartY(Int32 Y) {
        return SetRegionStart(mRegionStartX, Y);
    }

    Int32 ALandscapeStreamingProxy::GetRegionSizeX() const {
        return mRegionSizeX;
    }

    bool ALandscapeStreamingProxy::SetRegionSizeX(Int32 X) {
        if (X <= 0) {
            return false;
        }

        mRegionSizeX = X;

        return true;
    }

    Int32 ALandscapeStreamingProxy::GetRegionSizeY() const {
        return mRegionSizeY;
    }

    bool ALandscapeStreamingProxy::SetRegionSizeY(Int32 Y) {
        if (Y <= 0) {
            return false;
        }

        mRegionSizeY = Y;

        return true;
    }

    void ALandscapeStreamingProxy::OnWorldChanged(Engine::UWorld* PreviousWorld) {
        if (auto* Subsystem{ PreviousWorld != nullptr ? PreviousWorld->GetSubsystem<Engine::ULandscapeSubsystem>() : nullptr }; Subsystem != nullptr) {
            Subsystem->UnregisterLandscapeProxy(*this);
        }

        if (auto* Subsystem{ GetWorld() != nullptr ? GetWorld()->GetSubsystem<Engine::ULandscapeSubsystem>() : nullptr }; Subsystem != nullptr) {
            Subsystem->RegisterLandscapeProxy(*this);
        }

        const auto* Landscape{mLandscapeActorRef.Get()};
        const auto* Root{GetRootComponent()};
        if (GetWorld() == nullptr || Landscape == nullptr || Landscape->IsPendingDestroy() || Root == nullptr || Root->GetAttachParent() != nullptr ||
            (Landscape->GetWorld() != nullptr && Landscape->GetWorld() != GetWorld())) {
            return;
        }

        const auto* LandscapeRoot{Landscape->GetRootComponent()};
        if (LandscapeRoot == nullptr) {
            return;
        }

        for (const auto* Parent{LandscapeRoot->GetAttachParent()}; Parent != nullptr;) {
            const auto* Owner{Parent->GetOwner()};
            if (Owner == this) {
                return;
            }
            const auto* OwnerRoot{Owner != nullptr ? Owner->GetRootComponent() : nullptr};
            Parent = OwnerRoot != nullptr ? OwnerRoot->GetAttachParent() : nullptr;
        }

        // 저장된 원점을 루트 지형 격자에 맞추면 부착된 렌더 타일과 충돌 타일도 함께 이동합니다.
        for (const auto& TileRef : mLandscapeComponents) {
            if (const auto* Tile{TileRef.Get()}; Tile != nullptr && Tile->mQuadsPerSide != 0) {
                const float TileSize{Engine::LandscapeQuadSize.GetBase() * Tile->mQuadsPerSide};
                FTransform Transform{GetActorTransform()};
                const FVector Origin{LandscapeRoot->GetTransform().TransformPosition({TileSize * mRegionStartX, TileSize * mRegionStartY, 0.0f})};
                if (!Transform.mLocation.Equals(Origin, 0.0f)) {
                    Transform.mLocation = Origin;
                    SetActorTransform(Transform);
                }
                break;
            }
        }
    }

    bool ALandscapeStreamingProxy::SetRegionStart(Int32 X, Int32 Y) {
        if (X < 0 || Y < 0) {
            return false;
        }

        if (X == mRegionStartX && Y == mRegionStartY) {
            return true;
        }

        const auto Components{GetWorld() != nullptr ? GetLandscapeComponents() : Core::TArray<CoreUObject::TObjectRef<Engine::ULandscapeComponent>>{}};

        for (const auto& ComponentRef : Components) {
            const auto* Component{ComponentRef.Get()};

            if (Component != nullptr && Component->mQuadsPerSide != 0) {
                if (!OffsetOrigin(X - mRegionStartX, Y - mRegionStartY, Component->mQuadsPerSide)) {
                    return false;
                }

                break;
            }
        }

        mRegionStartX = X;
        mRegionStartY = Y;

        for (const auto& ComponentRef : Components) {
            if (auto* Component{ComponentRef.Get()}; Component != nullptr) {
                Component->UpdateTilePlacement();
            }
        }

        return true;
    }

    bool ALandscapeStreamingProxy::OffsetOrigin(Int32 X, Int32 Y, Uint32 QuadsPerSide) {
        const float TileSize{Engine::LandscapeQuadSize.GetBase() * QuadsPerSide};
        FTransform Transform{GetActorTransform()};
        Transform.mLocation = Transform.TransformPosition({TileSize * X, TileSize * Y, 0.0f});

        return SetActorTransform(Transform);
    }

}
