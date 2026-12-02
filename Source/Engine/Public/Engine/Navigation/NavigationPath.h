#pragma once

#include "Core/Math/FVector.h"
#include "Core/Types.h"

namespace Engine {

    enum class ENavigationPathStatus : Uint8 {
        NotBuilt,
        StartOutsideNavMesh,
        GoalOutsideNavMesh,
        Unreachable,
        Partial,
        Complete,
        QueryLimitExceeded,
        Failed
    };

    struct FNavigationPath {
        Engine::ENavigationPathStatus mStatus{Engine::ENavigationPathStatus::NotBuilt};
        Core::TArray<FVector> mPoints{};
    };

}
