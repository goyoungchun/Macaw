#pragma once

#include "Core/Math/FVector.h"

namespace Engine {

    FVector ToRecastPosition(const FVector& Position);
    FVector FromRecastPosition(const float* Position);

}
