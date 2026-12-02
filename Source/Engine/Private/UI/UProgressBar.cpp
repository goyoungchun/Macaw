#include "Engine/UI/UProgressBar.h"

#include <algorithm>
#include <cmath>

namespace Engine {

	UProgressBar::UProgressBar() = default;

	UProgressBar::~UProgressBar() = default;

	float UProgressBar::GetPercent() const {
		return mPercent;
	}

	bool UProgressBar::SetPercent(float Percent) {
		return SetPercentImmediate(Percent);
	}

	float UProgressBar::GetTargetPercent() const {
		return mTargetPercent;
	}

	bool UProgressBar::SetTargetPercent(float Percent) {
		if (!std::isfinite(Percent)) {
			return false;
		}

		mTargetPercent = std::clamp(Percent, 0.0f, 1.0f);

		if (mSmoothInterpSpeed <= 0.0f) {
			mPercent = mTargetPercent;
		}

		return true;
	}

	bool UProgressBar::SetPercentImmediate(float Percent) {
		if (!std::isfinite(Percent)) {
			return false;
		}

		const float Clamped{std::clamp(Percent, 0.0f, 1.0f)};
		mPercent = Clamped;
		mTargetPercent = Clamped;

		return true;
	}

	Engine::EProgressBarFillType UProgressBar::GetFillType() const {
		return mFillType;
	}

	bool UProgressBar::SetFillType(Engine::EProgressBarFillType FillType) {
		mFillType = FillType;

		return true;
	}

	float UProgressBar::GetSmoothInterpSpeed() const {
		return mSmoothInterpSpeed;
	}

	bool UProgressBar::SetSmoothInterpSpeed(float Speed) {
		if (!std::isfinite(Speed) || Speed < 0.0f) {
			return false;
		}

		mSmoothInterpSpeed = Speed;

		return true;
	}

	const FVector4& UProgressBar::GetBackgroundColor() const {
		return mBackgroundColor;
	}

	bool UProgressBar::SetBackgroundColor(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mBackgroundColor = Color;

		return true;
	}

	const FVector4& UProgressBar::GetFillColor() const {
		return mFillColor;
	}

	bool UProgressBar::SetFillColor(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mFillColor = Color;

		return true;
	}

	const FVector4& UProgressBar::GetBorderColor() const {
		return mBorderColor;
	}

	bool UProgressBar::SetBorderColor(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mBorderColor = Color;

		return true;
	}

	float UProgressBar::GetBorderThickness() const {
		return mBorderThickness;
	}

	bool UProgressBar::SetBorderThickness(float Thickness) {
		if (!std::isfinite(Thickness) || Thickness < 0.0f) {
			return false;
		}

		mBorderThickness = Thickness;

		return true;
	}

	void UProgressBar::NativeTick(float DeltaTime) {
		Engine::UWidget::NativeTick(DeltaTime);

		if (!std::isfinite(DeltaTime) || DeltaTime <= 0.0f) {
			return;
		}

		if (mSmoothInterpSpeed <= 0.0f) {
			mPercent = mTargetPercent;

			return;
		}

		const float Diff{mTargetPercent - mPercent};

		if (std::fabs(Diff) <= 0.0005f) {
			mPercent = mTargetPercent;
		} else {
			const float Alpha{std::clamp(DeltaTime * mSmoothInterpSpeed, 0.0f, 1.0f)};
			mPercent = std::clamp(mPercent + Diff * Alpha, 0.0f, 1.0f);
		}
	}

	void UProgressBar::CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const {
		if (!IsRendered()) {
			return;
		}

		const float Opacity{EffectiveOpacity * GetRenderOpacity()};

		if (Opacity <= 0.0001f || AllocatedRect.mWidth <= 0.0f || AllocatedRect.mHeight <= 0.0f) {
			return;
		}

		const Int32 ZOrder{BaseZOrder + GetZOrder()};
		const float Border{std::min(mBorderThickness, std::min(AllocatedRect.mWidth, AllocatedRect.mHeight) * 0.5f)};

		// 외곽 테두리 사각형 출력
		if (Border > 0.0f && mBorderColor.w > 0.0001f) {
			const FVector4 BorderFinal{mBorderColor.x, mBorderColor.y, mBorderColor.z, mBorderColor.w * Opacity};
			OutDrawList.AddSolidRect(AllocatedRect, BorderFinal, ZOrder);
		}

		// 내부 배경 사각형 출력
		const Engine::FWidgetRect InnerRect{
			AllocatedRect.mX + Border,
			AllocatedRect.mY + Border,
			std::max(0.0f, AllocatedRect.mWidth - Border * 2.0f),
			std::max(0.0f, AllocatedRect.mHeight - Border * 2.0f)
		};

		if (InnerRect.mWidth <= 0.0f || InnerRect.mHeight <= 0.0f) {
			return;
		}

		if (mBackgroundColor.w > 0.0001f) {
			const FVector4 BgFinal{mBackgroundColor.x, mBackgroundColor.y, mBackgroundColor.z, mBackgroundColor.w * Opacity};
			OutDrawList.AddSolidRect(InnerRect, BgFinal, ZOrder);
		}

		// 진행률에 따라 채워진 막대 영역 계산 및 출력
		const float ClampedPercent{std::clamp(mPercent, 0.0f, 1.0f)};

		if (ClampedPercent > 0.0001f && mFillColor.w > 0.0001f) {
			Engine::FWidgetRect FillRect{InnerRect};

			if (mFillType == Engine::EProgressBarFillType::LeftToRight) {
				FillRect.mWidth = InnerRect.mWidth * ClampedPercent;
			} else if (mFillType == Engine::EProgressBarFillType::RightToLeft) {
				FillRect.mWidth = InnerRect.mWidth * ClampedPercent;
				FillRect.mX = InnerRect.mX + (InnerRect.mWidth - FillRect.mWidth);
			} else {
				FillRect.mHeight = InnerRect.mHeight * ClampedPercent;
				FillRect.mY = InnerRect.mY + (InnerRect.mHeight - FillRect.mHeight);
			}

			const FVector4 FillFinal{mFillColor.x, mFillColor.y, mFillColor.z, mFillColor.w * Opacity};
			OutDrawList.AddSolidRect(FillRect, FillFinal, ZOrder);
		}
	}

}
