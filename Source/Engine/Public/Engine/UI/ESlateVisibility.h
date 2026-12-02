#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/Reflection/TNativeEnum.h"
#include "ESlateVisibility.generated.h"

namespace Engine {

	// 위젯의 표시 및 입력 히트 테스트 상태
	UENUM()
	enum class ESlateVisibility : Uint8 {
		Visible,
		Collapsed,
		Hidden,
		HitTestInvisible
	};

}
