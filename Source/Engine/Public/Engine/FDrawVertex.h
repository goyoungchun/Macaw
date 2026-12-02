#pragma once

#include "Core/Math/FVector.h"
#include "Core/Math/FVector4.h"

namespace Engine {

    struct FDrawVertex {
        FVector mPosition{};
        FVector4 mColor{};
    };

}
