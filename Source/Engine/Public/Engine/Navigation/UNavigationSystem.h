#pragma once

#include "Core/Math/FBox.h"
#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/Navigation/NavigationPath.h"
#include "Engine/Subsystem/UWorldSubsystem.h"
#include "UNavigationSystem.generated.h"

namespace Engine {

    class ANavigationData;
    class ANavMeshBoundsVolume;
    class FPrimitiveDrawInterface;

    UCLASS()
    class UNavigationSystem final : public Engine::UWorldSubsystem {
        GENERATED_BODY()

    public:
        Engine::ANavigationData* GetDefaultNavData() const;
        Engine::ANavigationData* EnsureDefaultNavData();

        Core::TArray<FBox> GetNavigationBounds() const;

        bool BuildNavigation(Core::FString& Error);
        Engine::FNavigationPath FindPath(const FVector& Start, const FVector& Goal) const;

        void DrawNavigation(Engine::FPrimitiveDrawInterface& DrawInterface) const;
        void DrawMovementPaths(Engine::FPrimitiveDrawInterface& DrawInterface, float Thickness) const;

    private:
        friend class ANavigationData;
        friend class ANavMeshBoundsVolume;

        void RegisterNavData(Engine::ANavigationData& NavData);
        void UnregisterNavData(Engine::ANavigationData& NavData);

        void RegisterBoundsVolume(Engine::ANavMeshBoundsVolume& Volume);
        void UnregisterBoundsVolume(Engine::ANavMeshBoundsVolume& Volume);

    private:
        Core::TArray<CoreUObject::TObjectRef<Engine::ANavigationData>> mNavData{};
        Core::TArray<CoreUObject::TObjectRef<Engine::ANavMeshBoundsVolume>> mBoundsVolumes{};
    };

}
