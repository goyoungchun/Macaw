#include "Engine/UI/UButton.h"

#include <utility>

namespace Engine {

	UButton::UButton() = default;

	UButton::~UButton() {
		if (mContent != nullptr) {
			mContent->SetParentWidget(nullptr);
		}
	}

	Engine::UWidget* UButton::SetContent(std::unique_ptr<Engine::UWidget> Content) {
		if (mContent != nullptr) {
			mContent->SetParentWidget(nullptr);
		}

		mContent = std::move(Content);

		if (mContent != nullptr) {
			mContent->SetParentWidget(this);
			mContent->SetOuter(this);
		}

		return mContent.get();
	}

	Engine::UWidget* UButton::GetContent() const {
		return mContent.get();
	}

	UButton::FOnClickedDelegate& UButton::GetOnClicked() {
		return mOnClicked;
	}

	void UButton::SetNormalColor(const FVector4& Color) {
		if (Color.IsFinite()) {
			mNormalColor = Color;
		}
	}

	void UButton::SetHoveredColor(const FVector4& Color) {
		if (Color.IsFinite()) {
			mHoveredColor = Color;
		}
	}

	void UButton::SetPressedColor(const FVector4& Color) {
		if (Color.IsFinite()) {
			mPressedColor = Color;
		}
	}

	bool UButton::IsHovered() const {
		return mHovered;
	}

	bool UButton::IsPressed() const {
		return mPressed;
	}

	void UButton::NativeTick(float DeltaTime) {
		Engine::UWidget::NativeTick(DeltaTime);

		if (mContent != nullptr) {
			mContent->NativeTick(DeltaTime);
		}
	}

	void UButton::CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const {
		if (!IsRendered()) {
			return;
		}

		const float Opacity{EffectiveOpacity * GetRenderOpacity()};

		if (Opacity <= 0.0001f) {
			return;
		}

		const FVector4& BaseColor{mPressed ? mPressedColor : (mHovered ? mHoveredColor : mNormalColor)};
		const FVector4 FinalColor{BaseColor.x, BaseColor.y, BaseColor.z, BaseColor.w * Opacity};
		const Int32 ZOrder{BaseZOrder + GetZOrder()};

		OutDrawList.AddSolidRect(AllocatedRect, FinalColor, ZOrder);

		if (mContent != nullptr && mContent->IsRendered()) {
			mContent->CollectDrawCommands(AllocatedRect, Opacity, ZOrder, OutDrawList);
		}
	}

	bool UButton::HandlePointerMove(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		if (!IsHitTestable()) {
			mHovered = false;

			return false;
		}

		mHovered = AllocatedRect.Contains(PointerPosition.x, PointerPosition.y);

		return mHovered;
	}

	bool UButton::HandlePointerDown(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		if (!IsHitTestable()) {
			mPressed = false;

			return false;
		}

		if (AllocatedRect.Contains(PointerPosition.x, PointerPosition.y)) {
			mPressed = true;

			return true;
		}

		mPressed = false;

		return false;
	}

	bool UButton::HandlePointerUp(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		const bool WasPressed{mPressed};
		mPressed = false;

		if (!IsHitTestable() || !WasPressed) {
			return false;
		}

		if (AllocatedRect.Contains(PointerPosition.x, PointerPosition.y)) {
			mOnClicked.Broadcast();

			return true;
		}

		return false;
	}

}
