#pragma once

#include "Core/Math/FBox.h"
#include "Engine/AActor.h"
#include "ANavMeshBoundsVolume.generated.h"

namespace Engine {

    UCLASS()
    class ANavMeshBoundsVolume final : public Engine::AActor {
        GENERATED_BODY()

    public:
        bool InitializeDefaultComponents() override;
        FBox GetNavigationBounds() const;

    private:
        void OnWorldChanged(Engine::UWorld* PreviousWorld) override;
    };

}
