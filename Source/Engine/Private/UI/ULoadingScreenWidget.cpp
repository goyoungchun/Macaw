#include "Engine/UI/ULoadingScreenWidget.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/UI/UCanvasPanel.h"
#include "Engine/UI/UImage.h"
#include "Engine/UI/UProgressBar.h"
#include "Engine/UI/UTextBlock.h"
#include "Engine/UI/UWidgetAsset.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace Engine {

	ULoadingScreenWidget::ULoadingScreenWidget() = default;

	ULoadingScreenWidget::~ULoadingScreenWidget() = default;

	void ULoadingScreenWidget::NativeConstruct() {
		Engine::UUserWidget::NativeConstruct();

		if (mRootCanvas == nullptr) {
			BuildWidgetTree();
		}

		HideImmediate();
	}

	void ULoadingScreenWidget::NativeTick(float DeltaTime) {
		Engine::UUserWidget::NativeTick(DeltaTime);

		if (mCustomWidget != nullptr) {
			mCustomWidget->NativeTick(DeltaTime);
		}

		if (!mActive) {
			return;
		}

		UpdatePercentLabel();

		if (mFadingOut && std::isfinite(DeltaTime) && DeltaTime > 0.0f) {
			mFadeElapsed += DeltaTime;

			if (mFadeDuration <= 0.0f || mFadeElapsed >= mFadeDuration) {
				HideImmediate();
			} else {
				const float Ratio{std::clamp(1.0f - (mFadeElapsed / mFadeDuration), 0.0f, 1.0f)};
				SetRenderOpacity(Ratio);
			}
		}
	}

	void ULoadingScreenWidget::ConfigureFullScreen(const Core::FString& Title, const Core::FString& Subtitle) {
		mCustomWidget.reset();

		if (mRootCanvas == nullptr) {
			BuildWidgetTree();
		}

		mActiveTitleText = mTitleText;
		mActiveStatusText = mStatusText;
		mActivePercentText = mPercentText;
		mActiveProgressBar = mProgressBar;

		ApplyLayout(Engine::ELoadingScreenLayout::FullScreen);
		SetTitleText(Title.empty() ? Core::FString{"Loading..."} : Title);
		SetStatusText(Subtitle.empty() ? Core::FString{"Preparing level transition"} : Subtitle);
		mActive = true;
		mFadingOut = false;
		mFadeElapsed = 0.0f;
		SetRenderOpacity(1.0f);
		SetVisibility(Engine::ESlateVisibility::HitTestInvisible);
	}

	void ULoadingScreenWidget::ConfigureBottomOverlay(const Core::FString& Title, const Core::FString& Subtitle) {
		mCustomWidget.reset();

		if (mRootCanvas == nullptr) {
			BuildWidgetTree();
		}

		mActiveTitleText = mTitleText;
		mActiveStatusText = mStatusText;
		mActivePercentText = mPercentText;
		mActiveProgressBar = mProgressBar;

		ApplyLayout(Engine::ELoadingScreenLayout::BottomOverlay);
		SetTitleText(Title.empty() ? Core::FString{"Traveling..."} : Title);
		SetStatusText(Subtitle.empty() ? Core::FString{"Preparing destination map"} : Subtitle);
		mActive = true;
		mFadingOut = false;
		mFadeElapsed = 0.0f;
		SetRenderOpacity(1.0f);
		SetVisibility(Engine::ESlateVisibility::HitTestInvisible);
	}

	bool ULoadingScreenWidget::ConfigureFromWidgetAsset(const Engine::UWidgetAsset* Asset, Asset::FAssetManager* Assets, const Core::FString& Title, const Core::FString& Subtitle) {
		if (Asset == nullptr) {
			return false;
		}

		Engine::FWidgetAssetBindings Bindings{};
		std::unique_ptr<Engine::UUserWidget> Instance{Asset->CreateUserWidget(Assets, &Bindings)};

		if (Instance == nullptr) {
			return false;
		}

		Instance->SetOuter(this);
		mCustomWidget = std::move(Instance);
		mActiveTitleText = Bindings.mTitleText;
		mActiveStatusText = Bindings.mStatusText;
		mActivePercentText = Bindings.mPercentText;
		mActiveProgressBar = Bindings.mProgressBar;

		if (!Title.empty()) {
			SetTitleText(Title);
		}

		if (!Subtitle.empty()) {
			SetStatusText(Subtitle);
		}

		mActive = true;
		mFadingOut = false;
		mFadeElapsed = 0.0f;
		SetRenderOpacity(1.0f);
		SetVisibility(Engine::ESlateVisibility::HitTestInvisible);

		return true;
	}

	void ULoadingScreenWidget::CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const {
		if (!IsRendered()) {
			return;
		}

		const float NextOpacity{EffectiveOpacity * GetRenderOpacity()};

		if (NextOpacity <= 0.0001f) {
			return;
		}

		if (mCustomWidget != nullptr) {
			mCustomWidget->CollectDrawCommands(AllocatedRect, NextOpacity, BaseZOrder + GetZOrder(), OutDrawList);

			return;
		}

		Engine::UUserWidget::CollectDrawCommands(AllocatedRect, EffectiveOpacity, BaseZOrder, OutDrawList);
	}

	void ULoadingScreenWidget::SetTitleText(const Core::FString& Title) {
		Engine::UTextBlock* Target{mActiveTitleText != nullptr ? mActiveTitleText : mTitleText};

		if (Target != nullptr) {
			Target->SetText(Title);
		}
	}

	void ULoadingScreenWidget::SetStatusText(const Core::FString& Status) {
		Engine::UTextBlock* Target{mActiveStatusText != nullptr ? mActiveStatusText : mStatusText};

		if (Target != nullptr) {
			Target->SetText(Status);
		}
	}

	void ULoadingScreenWidget::SetProgressPercent(float Percent, bool Immediate) {
		Engine::UProgressBar* Target{mActiveProgressBar != nullptr ? mActiveProgressBar : mProgressBar};

		if (Target == nullptr) {
			return;
		}

		if (Immediate) {
			Target->SetPercentImmediate(Percent);
		} else {
			Target->SetTargetPercent(Percent);
		}

		UpdatePercentLabel();
	}

	void ULoadingScreenWidget::BeginFadeOut(float DurationSeconds) {
		if (!mActive) {
			return;
		}

		if (!std::isfinite(DurationSeconds) || DurationSeconds <= 0.0f) {
			HideImmediate();

			return;
		}

		mFadingOut = true;
		mFadeDuration = DurationSeconds;
		mFadeElapsed = 0.0f;
	}

	void ULoadingScreenWidget::HideImmediate() {
		mActive = false;
		mFadingOut = false;
		mFadeElapsed = 0.0f;
		SetRenderOpacity(0.0f);
		SetVisibility(Engine::ESlateVisibility::Collapsed);
	}

	bool ULoadingScreenWidget::IsLoadingActive() const {
		return mActive;
	}

	bool ULoadingScreenWidget::IsFadingOut() const {
		return mFadingOut;
	}

	Engine::UProgressBar* ULoadingScreenWidget::GetProgressBar() const {
		return mActiveProgressBar != nullptr ? mActiveProgressBar : mProgressBar;
	}

	void ULoadingScreenWidget::BuildWidgetTree() {
		std::unique_ptr<Engine::UCanvasPanel> Canvas{CoreUObject::NewObject<Engine::UCanvasPanel>()};
		Canvas->SetName("LoadingCanvas");
		Canvas->SetAnchors({0.0f, 0.0f}, {1.0f, 1.0f});
		Canvas->SetOffsets(0.0f, 0.0f, 0.0f, 0.0f);
		mRootCanvas = Canvas.get();

		std::unique_ptr<Engine::UImage> Backdrop{CoreUObject::NewObject<Engine::UImage>()};
		Backdrop->SetName("LoadingBackdrop");
		Backdrop->SetColorAndOpacity({0.05f, 0.06f, 0.09f, 0.96f});
		Backdrop->SetZOrder(0);
		mBackdrop = Backdrop.get();
		mRootCanvas->AddChild(std::move(Backdrop));

		std::unique_ptr<Engine::UImage> Accent{CoreUObject::NewObject<Engine::UImage>()};
		Accent->SetName("LoadingAccent");
		Accent->SetColorAndOpacity({0.20f, 0.72f, 0.95f, 0.85f});
		Accent->SetZOrder(1);
		mAccentLine = Accent.get();
		mRootCanvas->AddChild(std::move(Accent));

		std::unique_ptr<Engine::UTextBlock> Title{CoreUObject::NewObject<Engine::UTextBlock>()};
		Title->SetName("LoadingTitle");
		Title->SetText("Loading...");
		Title->SetFontSize(34.0f);
		Title->SetColorAndOpacity({0.95f, 0.97f, 1.0f, 1.0f});
		Title->SetHorizontalAlignment(Engine::EWidgetHorizontalAlignment::Left);
		Title->SetVerticalAlignment(Engine::EWidgetVerticalAlignment::Bottom);
		Title->SetZOrder(2);
		mTitleText = Title.get();
		mRootCanvas->AddChild(std::move(Title));

		std::unique_ptr<Engine::UTextBlock> Status{CoreUObject::NewObject<Engine::UTextBlock>()};
		Status->SetName("LoadingStatus");
		Status->SetText("Preparing level transition");
		Status->SetFontSize(18.0f);
		Status->SetColorAndOpacity({0.72f, 0.78f, 0.86f, 0.95f});
		Status->SetHorizontalAlignment(Engine::EWidgetHorizontalAlignment::Left);
		Status->SetVerticalAlignment(Engine::EWidgetVerticalAlignment::Top);
		Status->SetZOrder(2);
		mStatusText = Status.get();
		mRootCanvas->AddChild(std::move(Status));

		std::unique_ptr<Engine::UTextBlock> Percent{CoreUObject::NewObject<Engine::UTextBlock>()};
		Percent->SetName("LoadingPercent");
		Percent->SetText("0%");
		Percent->SetFontSize(22.0f);
		Percent->SetColorAndOpacity({0.85f, 0.93f, 1.0f, 1.0f});
		Percent->SetHorizontalAlignment(Engine::EWidgetHorizontalAlignment::Right);
		Percent->SetVerticalAlignment(Engine::EWidgetVerticalAlignment::Bottom);
		Percent->SetZOrder(2);
		mPercentText = Percent.get();
		mRootCanvas->AddChild(std::move(Percent));

		std::unique_ptr<Engine::UProgressBar> Bar{CoreUObject::NewObject<Engine::UProgressBar>()};
		Bar->SetName("LoadingProgressBar");
		Bar->SetBackgroundColor({0.11f, 0.14f, 0.19f, 0.95f});
		Bar->SetFillColor({0.20f, 0.72f, 0.95f, 1.0f});
		Bar->SetBorderColor({0.34f, 0.46f, 0.60f, 0.95f});
		Bar->SetBorderThickness(2.0f);
		Bar->SetSmoothInterpSpeed(10.0f);
		Bar->SetZOrder(2);
		mProgressBar = Bar.get();
		mRootCanvas->AddChild(std::move(Bar));

		SetRootWidget(std::move(Canvas));
		ApplyLayout(Engine::ELoadingScreenLayout::FullScreen);
	}

	void ULoadingScreenWidget::ApplyLayout(Engine::ELoadingScreenLayout Layout) {
		mLayout = Layout;

		if (Layout == Engine::ELoadingScreenLayout::FullScreen) {
			if (mBackdrop != nullptr) {
				mBackdrop->SetAnchors({0.0f, 0.0f}, {1.0f, 1.0f});
				mBackdrop->SetOffsets(0.0f, 0.0f, 0.0f, 0.0f);
				mBackdrop->SetColorAndOpacity({0.05f, 0.06f, 0.09f, 0.96f});
			}

			if (mAccentLine != nullptr) {
				mAccentLine->SetAnchors({0.18f, 0.72f}, {0.82f, 0.72f});
				mAccentLine->SetOffsets(0.0f, -54.0f, 0.0f, 2.0f);
			}

			if (mTitleText != nullptr) {
				mTitleText->SetAnchors({0.18f, 0.72f}, {0.68f, 0.72f});
				mTitleText->SetOffsets(0.0f, -96.0f, 0.0f, 40.0f);
				mTitleText->SetFontSize(34.0f);
			}

			if (mPercentText != nullptr) {
				mPercentText->SetAnchors({0.68f, 0.72f}, {0.82f, 0.72f});
				mPercentText->SetOffsets(0.0f, -90.0f, 0.0f, 34.0f);
				mPercentText->SetFontSize(24.0f);
			}

			if (mProgressBar != nullptr) {
				mProgressBar->SetAnchors({0.18f, 0.72f}, {0.82f, 0.72f});
				mProgressBar->SetOffsets(0.0f, -36.0f, 0.0f, 20.0f);
			}

			if (mStatusText != nullptr) {
				mStatusText->SetAnchors({0.18f, 0.72f}, {0.82f, 0.72f});
				mStatusText->SetOffsets(0.0f, -6.0f, 0.0f, 28.0f);
				mStatusText->SetFontSize(18.0f);
			}

			return;
		}

		// 중간 맵 체류 중에는 장면을 가리지 않도록 하단 바 형태로 배치
		if (mBackdrop != nullptr) {
			mBackdrop->SetAnchors({0.0f, 0.84f}, {1.0f, 1.0f});
			mBackdrop->SetOffsets(0.0f, 0.0f, 0.0f, 0.0f);
			mBackdrop->SetColorAndOpacity({0.04f, 0.05f, 0.08f, 0.76f});
		}

		if (mAccentLine != nullptr) {
			mAccentLine->SetAnchors({0.0f, 0.84f}, {1.0f, 0.84f});
			mAccentLine->SetOffsets(0.0f, 0.0f, 0.0f, 2.0f);
		}

		if (mTitleText != nullptr) {
			mTitleText->SetAnchors({0.08f, 0.88f}, {0.72f, 0.88f});
			mTitleText->SetOffsets(0.0f, -14.0f, 0.0f, 26.0f);
			mTitleText->SetFontSize(22.0f);
		}

		if (mPercentText != nullptr) {
			mPercentText->SetAnchors({0.72f, 0.88f}, {0.92f, 0.88f});
			mPercentText->SetOffsets(0.0f, -14.0f, 0.0f, 26.0f);
			mPercentText->SetFontSize(20.0f);
		}

		if (mProgressBar != nullptr) {
			mProgressBar->SetAnchors({0.08f, 0.93f}, {0.92f, 0.93f});
			mProgressBar->SetOffsets(0.0f, -8.0f, 0.0f, 14.0f);
		}

		if (mStatusText != nullptr) {
			mStatusText->SetAnchors({0.08f, 0.96f}, {0.92f, 0.96f});
			mStatusText->SetOffsets(0.0f, -2.0f, 0.0f, 20.0f);
			mStatusText->SetFontSize(15.0f);
		}
	}

	void ULoadingScreenWidget::UpdatePercentLabel() {
		Engine::UProgressBar* Bar{mActiveProgressBar != nullptr ? mActiveProgressBar : mProgressBar};
		Engine::UTextBlock* PercentLabel{mActivePercentText != nullptr ? mActivePercentText : mPercentText};

		if (Bar == nullptr || PercentLabel == nullptr) {
			return;
		}

		const Int32 RoundedPercent{static_cast<Int32>(std::round(std::clamp(Bar->GetPercent(), 0.0f, 1.0f) * 100.0f))};
		PercentLabel->SetText(std::to_string(RoundedPercent) + "%");
	}

}
