#pragma once

#include "Core/Math/FVector2.h"
#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/UObject.h"
#include "Engine/UI/ESlateVisibility.h"
#include "Engine/UI/FWidgetDrawList.h"
#include "UWidget.generated.h"

namespace Engine {

	// 부모 영역 대비 앵커, 오프셋, 피벗 정렬을 정의하는 배치 데이터
	struct FWidgetAnchorData {
		FVector2 mAnchorMin{0.0f, 0.0f};
		FVector2 mAnchorMax{0.0f, 0.0f};
		float mOffsetLeft{};
		float mOffsetTop{};
		float mOffsetRight{100.0f};
		float mOffsetBottom{40.0f};
		FVector2 mAlignment{0.0f, 0.0f};
	};

	// 모든 인게임 UI 요소의 기반 위젯 클래스
	UCLASS(Abstract)
	class UWidget : public CoreUObject::UObject {
		GENERATED_BODY()

	public:
		UWidget();
		~UWidget() override;

	public:
		Engine::ESlateVisibility GetVisibility() const;
		bool SetVisibility(Engine::ESlateVisibility Visibility);
		bool IsRendered() const;
		bool IsHitTestable() const;

		float GetRenderOpacity() const;
		bool SetRenderOpacity(float Opacity);

		Int32 GetZOrder() const;
		bool SetZOrder(Int32 ZOrder);

		const Engine::FWidgetAnchorData& GetAnchorData() const;
		void SetAnchorData(const Engine::FWidgetAnchorData& AnchorData);
		void SetAnchors(const FVector2& AnchorMin, const FVector2& AnchorMax);
		void SetOffsets(float Left, float Top, float Right, float Bottom);
		void SetAlignment(const FVector2& Alignment);

		Engine::UWidget* GetParentWidget() const;
		void SetParentWidget(Engine::UWidget* Parent);

		// 부모 사각형을 기준으로 자신의 화면 픽셀 영역 계산
		Engine::FWidgetRect ComputeRect(const Engine::FWidgetRect& ParentRect) const;

		// 매 프레임 위젯 상태 갱신
		virtual void NativeTick(float DeltaTime);

		// 자신과 하위 위젯의 그리기 커맨드를 드로우 리스트에 추가
		virtual void CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const;

		// 포인터 입력 처리 확장 지점
		virtual bool HandlePointerMove(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition);
		virtual bool HandlePointerDown(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition);
		virtual bool HandlePointerUp(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition);

	private:
		UPROPERTY(Edit, Serialize, Category = "Appearance", Getter = GetVisibility, Setter = SetVisibility)
		Engine::ESlateVisibility mVisibility{Engine::ESlateVisibility::Visible};

		UPROPERTY(Edit, Serialize, Category = "Appearance", Getter = GetRenderOpacity, Setter = SetRenderOpacity)
		float mRenderOpacity{1.0f};

		UPROPERTY(Edit, Serialize, Category = "Layout", Getter = GetZOrder, Setter = SetZOrder)
		Int32 mZOrder{};

		Engine::FWidgetAnchorData mAnchorData{};
		Engine::UWidget* mParent{};
	};

}
