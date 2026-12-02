#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/UI/UWidget.h"

#include <memory>

#include "UUserWidget.generated.h"

namespace Engine {

	class AHUD;
	class UWorld;

	// 루트 위젯 트리를 소유하고 생명주기 콜백을 제공하는 사용자 위젯 기반 클래스
	UCLASS()
	class UUserWidget : public Engine::UWidget {
		GENERATED_BODY()

	public:
		UUserWidget();
		~UUserWidget() override;

	public:
		// 위젯이 뷰포트에 처음 올라갈 때 호출되는 초기화 지점
		virtual void NativeConstruct();

		// 위젯이 제거되거나 파괴되기 전에 호출되는 정리 지점
		virtual void NativeDestruct();

		Engine::UWidget* SetRootWidget(std::unique_ptr<Engine::UWidget> RootWidget);
		Engine::UWidget* GetRootWidget() const;

		// 현재 월드의 HUD에 이 위젯을 등록하고 뷰포트에 표시
		static bool AddWidgetToWorldHUD(Engine::UWorld* World, std::unique_ptr<Engine::UUserWidget> Widget, Int32 ZOrder = 0);

		// 자신을 소유한 HUD에서 제거 요청
		bool RemoveFromParent();

		bool IsConstructed() const;
		bool IsInViewport() const;
		void SetOwningHUD(Engine::AHUD* Hud);
		Engine::AHUD* GetOwningHUD() const;

		void NativeTick(float DeltaTime) override;
		void CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const override;
		bool HandlePointerMove(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) override;
		bool HandlePointerDown(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) override;
		bool HandlePointerUp(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) override;

	private:
		std::unique_ptr<Engine::UWidget> mRootWidget{};
		CoreUObject::TObjectRef<Engine::AHUD> mOwningHUD{};
		bool mConstructed{};
		bool mInViewport{};
	};

}
