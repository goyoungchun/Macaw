/**
 * @file ALandscapeActor.h
 * @brief Landscape 컴포넌트를 루트로 두는 지형 액터입니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/AActor.h"
#include "ALandscapeActor.generated.h"

namespace Engine {

    UCLASS()
    class ALandscapeActor final : public Engine::AActor {
        GENERATED_BODY()

    public:
        bool InitializeDefaultComponents() override;
    };

}
