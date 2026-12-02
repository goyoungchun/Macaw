#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/Reflection/TNativeEnum.h"
#include "EProgressBarFillType.generated.h"

namespace Engine {

	// 프로그레스 바가 채워지는 방향
	UENUM()
	enum class EProgressBarFillType : Uint8 {
		LeftToRight,
		RightToLeft,
		BottomToTop
	};

}
