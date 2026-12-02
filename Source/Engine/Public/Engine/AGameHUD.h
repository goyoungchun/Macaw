#pragma once

#include "Core/ReflectionMacros.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/AHUD.h"
#include "Engine/UI/UUserWidget.h"

#include <concepts>
#include <utility>

#include "AGameHUD.generated.h"

namespace Engine {

	// 기본 게임 HUD 액터로 위젯 생성 및 추가 편의 함수를 제공
	UCLASS()
	class AGameHUD : public Engine::AHUD {
		GENERATED_BODY()

	public:
		AGameHUD();
		~AGameHUD() override;

	public:
		template <typename T>
			requires std::derived_from<T, Engine::UUserWidget>
		T* CreateAndAddWidget(Int32 ZOrder = 0);
	};

	template <typename T>
		requires std::derived_from<T, Engine::UUserWidget>
	T* AGameHUD::CreateAndAddWidget(Int32 ZOrder) {
		std::unique_ptr<T> Widget{CoreUObject::NewObject<T>()};

		if (Widget == nullptr) {
			return nullptr;
		}

		T* RawWidget{Widget.get()};

		return AddWidget(std::move(Widget), ZOrder) ? RawWidget : nullptr;
	}

}
