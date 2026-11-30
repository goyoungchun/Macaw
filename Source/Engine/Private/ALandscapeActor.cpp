/**
 * @file ALandscapeActor.cpp
 * @brief 배치 시 Landscape 컴포넌트를 생성합니다.
 * @ingroup Engine
 */

#include "Engine/ALandscapeActor.h"

#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/ULandscapeComponent.h"

namespace Engine {

    bool Engine::ALandscapeActor::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Component{CoreUObject::NewObject<Engine::ULandscapeComponent>()};
        Component->SetName("LandscapeComponent");
        return AddComponent(std::move(Component));
    }

}
