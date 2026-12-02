#pragma once

#include "Core/ReflectionMacros.h"
#include "Engine/UI/UPanelWidget.h"
#include "UCanvasPanel.generated.h"

namespace Engine {

	// 앵커와 오프셋을 사용해 자식 위젯을 자유 좌표에 배치하는 캔버스 패널
	UCLASS()
	class UCanvasPanel : public Engine::UPanelWidget {
		GENERATED_BODY()

	public:
		UCanvasPanel();
		~UCanvasPanel() override;

	public:
		void CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const override;
		bool HandlePointerMove(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) override;
		bool HandlePointerDown(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) override;
		bool HandlePointerUp(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) override;
	};

}
