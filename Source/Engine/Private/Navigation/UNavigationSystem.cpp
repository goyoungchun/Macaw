#include "Engine/Navigation/UNavigationSystem.h"

#include "CoreUObject/Reflection/Cast.h"
#include "Engine/Component/UPathFollowingComponent.h"
#include "Engine/Navigation/ANavMeshBoundsVolume.h"
#include "Engine/Navigation/ARecastNavMesh.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

#include <algorithm>

namespace Engine {

    Engine::ANavigationData* UNavigationSystem::GetDefaultNavData() const {
        for (const auto& Reference : mNavData) {
            if (auto* NavData{Reference.Get()}; NavData != nullptr && !NavData->IsPendingDestroy()) {
                return NavData;
            }
        }

        return nullptr;
    }

    Engine::ANavigationData* UNavigationSystem::EnsureDefaultNavData() {
        if (auto* NavData{GetDefaultNavData()}; NavData != nullptr) {
            return NavData;
        }

        auto* World{GetWorld()};

        if (World == nullptr || GetNavigationBounds().empty()) {
            return nullptr;
        }

        auto* NavData{CoreUObject::Cast<Engine::ARecastNavMesh>(World->SpawnActor(Engine::ARecastNavMesh::StaticClass()))};

        if (NavData != nullptr) {
            NavData->SetName("RecastNavMesh-Default");
        }

        return NavData;
    }

    Core::TArray<FBox> UNavigationSystem::GetNavigationBounds() const {
        Core::TArray<FBox> Bounds{};
        Bounds.reserve(mBoundsVolumes.size());

        for (const auto& Reference : mBoundsVolumes) {
            const auto* Volume{Reference.Get()};

            if (Volume == nullptr || Volume->IsPendingDestroy()) {
                continue;
            }

            const FBox Box{Volume->GetNavigationBounds()};

            if (Box.mMinimum.IsFinite() && Box.mMaximum.IsFinite() && Box.mMinimum.x < Box.mMaximum.x && Box.mMinimum.y < Box.mMaximum.y && Box.mMinimum.z < Box.mMaximum.z) {
                Bounds.push_back(Box);
            }
        }

        return Bounds;
    }

    bool UNavigationSystem::BuildNavigation(Core::FString& Error) {
        auto* NavData{EnsureDefaultNavData()};

        if (NavData == nullptr) {
            Error = "Place a valid NavMesh Bounds Volume to build navigation.";

            return false;
        }

        return NavData->BuildNavigation(GetNavigationBounds(), Error);
    }

    Engine::FNavigationPath UNavigationSystem::FindPath(const FVector& Start, const FVector& Goal) const {
        const auto* NavData{GetDefaultNavData()};

        return NavData != nullptr ? NavData->FindPath(Start, Goal) : Engine::FNavigationPath{};
    }

    void UNavigationSystem::DrawNavigation(Engine::FPrimitiveDrawInterface& DrawInterface) const {
        if (const auto* NavData{GetDefaultNavData()}; NavData != nullptr) {
            NavData->DrawNavigation(DrawInterface);
        }
    }

    void UNavigationSystem::DrawMovementPaths(Engine::FPrimitiveDrawInterface& DrawInterface, float Thickness) const {
        const auto* World{GetWorld()};
        if (World == nullptr) {
            return;
        }

        for (const auto* Level : World->GetActiveLevels()) {
            for (const auto& Actor : Level->GetActors()) {
                if (Actor == nullptr || Actor->IsPendingDestroy()) {
                    continue;
                }

                for (const auto& Component : Actor->GetComponents()) {
                    const auto* PathFollowing{CoreUObject::Cast<Engine::UPathFollowingComponent>(Component.get())};
                    if (PathFollowing != nullptr && PathFollowing->IsRegistered()) {
                        PathFollowing->DrawMovementPath(DrawInterface, Thickness);
                    }
                }
            }
        }
    }

    void UNavigationSystem::RegisterNavData(Engine::ANavigationData& NavData) {
        const auto Reference{CoreUObject::MakeObjectRef(&NavData)};

        if (std::ranges::find(mNavData, Reference) == mNavData.end()) {
            mNavData.push_back(Reference);
        }
    }

    void UNavigationSystem::UnregisterNavData(Engine::ANavigationData& NavData) {
        std::erase(mNavData, CoreUObject::MakeObjectRef(&NavData));
    }

    void UNavigationSystem::RegisterBoundsVolume(Engine::ANavMeshBoundsVolume& Volume) {
        const auto Reference{CoreUObject::MakeObjectRef(&Volume)};

        if (std::ranges::find(mBoundsVolumes, Reference) == mBoundsVolumes.end()) {
            mBoundsVolumes.push_back(Reference);
        }
    }

    void UNavigationSystem::UnregisterBoundsVolume(Engine::ANavMeshBoundsVolume& Volume) {
        std::erase(mBoundsVolumes, CoreUObject::MakeObjectRef(&Volume));
    }

}
