#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "Engine/UI/UWidget.h"

#include <memory>

#include "UPanelWidget.generated.h"

namespace Engine {

	// 여러 자식 위젯을 소유하고 계층을 구성하는 추상 패널 위젯
	UCLASS(Abstract)
	class UPanelWidget : public Engine::UWidget {
		GENERATED_BODY()

	public:
		UPanelWidget();
		~UPanelWidget() override;

	public:
		Engine::UWidget* AddChild(std::unique_ptr<Engine::UWidget> Child);
		bool RemoveChild(Engine::UWidget* Child);
		void ClearChildren();

		const Core::TArray<std::unique_ptr<Engine::UWidget>>& GetChildren() const;
		Index_t GetChildrenCount() const;

		void NativeTick(float DeltaTime) override;

	protected:
		Core::TArray<std::unique_ptr<Engine::UWidget>> mChildren{};
	};

}
