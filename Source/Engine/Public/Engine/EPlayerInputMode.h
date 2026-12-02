#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/Reflection/TNativeEnum.h"
#include "EPlayerInputMode.generated.h"

namespace Engine {

	// 플레이어 컨트롤러가 게임과 UI 중 어디로 입력을 보낼지 결정하는 모드
	UENUM()
	enum class EPlayerInputMode : Uint8 {
		GameOnly,
		UIOnly,
		GameAndUI
	};

}
