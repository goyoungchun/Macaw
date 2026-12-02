#include "Engine/Navigation/ANavMeshBoundsVolume.h"

#include "Core/Literals/UnitLiterals.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UBoxComponent.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorld.h"
#include "PhysicsRuntime/CollisionTypes.h"

using namespace Core::Literals;

namespace Engine {

    bool ANavMeshBoundsVolume::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Box{CoreUObject::NewObject<Engine::UBoxComponent>()};
        Box->SetName("Bounds");
        Box->SetBoxExtent({(5_m).GetBase(), (5_m).GetBase(), (2_m).GetBase()});
        Box->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        Box->SetGenerateOverlapEvents(false);
        Box->SetShapeColor({0.3f, 0.85f, 0.4f, 1.0f});
        Box->SetDrawOnlyIfSelected(true);

        return AddComponent(std::move(Box));
    }

    FBox ANavMeshBoundsVolume::GetNavigationBounds() const {
        const auto* Box{CoreUObject::Cast<Engine::UBoxComponent>(GetRootComponent())};

        return Box != nullptr ? Box->GetWorldBounds() : FBox{};
    }

    void ANavMeshBoundsVolume::OnWorldChanged(Engine::UWorld* PreviousWorld) {
        if (auto* NavigationSystem{PreviousWorld != nullptr ? PreviousWorld->GetSubsystem<Engine::UNavigationSystem>() : nullptr}; NavigationSystem != nullptr) {
            NavigationSystem->UnregisterBoundsVolume(*this);
        }

        if (auto* NavigationSystem{GetWorld() != nullptr ? GetWorld()->GetSubsystem<Engine::UNavigationSystem>() : nullptr}; NavigationSystem != nullptr) {
            NavigationSystem->RegisterBoundsVolume(*this);
        }
    }

}
