#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/Reflection/TNativeEnum.h"
#include "ELevelTransitionMode.generated.h"

namespace Engine {

	// 트리거 볼륨에서 선택하는 레벨 전환 방식
	UENUM()
	enum class ELevelTransitionMode : Uint8 {
		Direct,
		LoadingScreen
	};

}
