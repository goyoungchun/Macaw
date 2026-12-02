#include "Engine/UI/UWidget.h"

#include <algorithm>
#include <cmath>

namespace Engine {

	UWidget::UWidget() = default;

	UWidget::~UWidget() = default;

	Engine::ESlateVisibility UWidget::GetVisibility() const {
		return mVisibility;
	}

	bool UWidget::SetVisibility(Engine::ESlateVisibility Visibility) {
		mVisibility = Visibility;

		return true;
	}

	bool UWidget::IsRendered() const {
		return mVisibility == Engine::ESlateVisibility::Visible || mVisibility == Engine::ESlateVisibility::HitTestInvisible;
	}

	bool UWidget::IsHitTestable() const {
		return mVisibility == Engine::ESlateVisibility::Visible;
	}

	float UWidget::GetRenderOpacity() const {
		return mRenderOpacity;
	}

	bool UWidget::SetRenderOpacity(float Opacity) {
		if (!std::isfinite(Opacity)) {
			return false;
		}

		mRenderOpacity = std::clamp(Opacity, 0.0f, 1.0f);

		return true;
	}

	Int32 UWidget::GetZOrder() const {
		return mZOrder;
	}

	bool UWidget::SetZOrder(Int32 ZOrder) {
		mZOrder = ZOrder;

		return true;
	}

	const Engine::FWidgetAnchorData& UWidget::GetAnchorData() const {
		return mAnchorData;
	}

	void UWidget::SetAnchorData(const Engine::FWidgetAnchorData& AnchorData) {
		mAnchorData = AnchorData;
	}

	void UWidget::SetAnchors(const FVector2& AnchorMin, const FVector2& AnchorMax) {
		mAnchorData.mAnchorMin = AnchorMin;
		mAnchorData.mAnchorMax = AnchorMax;
	}

	void UWidget::SetOffsets(float Left, float Top, float Right, float Bottom) {
		mAnchorData.mOffsetLeft = Left;
		mAnchorData.mOffsetTop = Top;
		mAnchorData.mOffsetRight = Right;
		mAnchorData.mOffsetBottom = Bottom;
	}

	void UWidget::SetAlignment(const FVector2& Alignment) {
		mAnchorData.mAlignment = Alignment;
	}

	Engine::UWidget* UWidget::GetParentWidget() const {
		return mParent;
	}

	void UWidget::SetParentWidget(Engine::UWidget* Parent) {
		mParent = Parent;
	}

	Engine::FWidgetRect UWidget::ComputeRect(const Engine::FWidgetRect& ParentRect) const {
		Engine::FWidgetRect Result{};
		const bool StretchX{std::fabs(mAnchorData.mAnchorMax.x - mAnchorData.mAnchorMin.x) > 0.0001f};
		const bool StretchY{std::fabs(mAnchorData.mAnchorMax.y - mAnchorData.mAnchorMin.y) > 0.0001f};

		if (StretchX) {
			const float MinX{ParentRect.mX + ParentRect.mWidth * mAnchorData.mAnchorMin.x + mAnchorData.mOffsetLeft};
			const float MaxX{ParentRect.mX + ParentRect.mWidth * mAnchorData.mAnchorMax.x - mAnchorData.mOffsetRight};
			Result.mX = MinX;
			Result.mWidth = std::max(0.0f, MaxX - MinX);
		} else {
			const float AnchorX{ParentRect.mX + ParentRect.mWidth * mAnchorData.mAnchorMin.x};
			Result.mWidth = std::max(0.0f, mAnchorData.mOffsetRight);
			Result.mX = AnchorX + mAnchorData.mOffsetLeft - Result.mWidth * mAnchorData.mAlignment.x;
		}

		if (StretchY) {
			const float MinY{ParentRect.mY + ParentRect.mHeight * mAnchorData.mAnchorMin.y + mAnchorData.mOffsetTop};
			const float MaxY{ParentRect.mY + ParentRect.mHeight * mAnchorData.mAnchorMax.y - mAnchorData.mOffsetBottom};
			Result.mY = MinY;
			Result.mHeight = std::max(0.0f, MaxY - MinY);
		} else {
			const float AnchorY{ParentRect.mY + ParentRect.mHeight * mAnchorData.mAnchorMin.y};
			Result.mHeight = std::max(0.0f, mAnchorData.mOffsetBottom);
			Result.mY = AnchorY + mAnchorData.mOffsetTop - Result.mHeight * mAnchorData.mAlignment.y;
		}

		return Result;
	}

	void UWidget::NativeTick(float DeltaTime) {
		(void)DeltaTime;
	}

	void UWidget::CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const {
		(void)AllocatedRect;
		(void)EffectiveOpacity;
		(void)BaseZOrder;
		(void)OutDrawList;
	}

	bool UWidget::HandlePointerMove(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		(void)AllocatedRect;
		(void)PointerPosition;

		return false;
	}

	bool UWidget::HandlePointerDown(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		(void)AllocatedRect;
		(void)PointerPosition;

		return false;
	}

	bool UWidget::HandlePointerUp(const Engine::FWidgetRect& AllocatedRect, const FVector2& PointerPosition) {
		(void)AllocatedRect;
		(void)PointerPosition;

		return false;
	}

}
