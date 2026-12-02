#include "Navigation/RecastHelpers.h"

namespace Engine {

    FVector ToRecastPosition(const FVector& Position) {
        return {-Position.x, Position.z, -Position.y};
    }

    FVector FromRecastPosition(const float* Position) {
        return {-Position[0], -Position[2], Position[1]};
    }

}
