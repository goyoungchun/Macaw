#include "Engine/Subsystem/ULoadingScreenSubsystem.h"
#include "Core/FilePath.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/UI/FWidgetDrawList.h"
#include "Engine/UI/ULoadingScreenWidget.h"
#include "Engine/UI/UWidgetAsset.h"
#include "Engine/UI/WidgetAssets.h"

#include <algorithm>
#include <cmath>

namespace Engine {

	namespace {
		constexpr Int32 LoadingScreenTopZOrder = 10000;
	}

	ULoadingScreenSubsystem::ULoadingScreenSubsystem() = default;

	ULoadingScreenSubsystem::~ULoadingScreenSubsystem() {
		DetachLoadingStatusSink();
	}

	void ULoadingScreenSubsystem::Initialize() {
		Engine::UGameInstanceSubsystem::Initialize();

		if (mLoadingWidget == nullptr) {
			mLoadingWidget = CoreUObject::NewObject<Engine::ULoadingScreenWidget>();

			if (mLoadingWidget != nullptr) {
				mLoadingWidget->SetName("LoadingScreenWidget");
				mLoadingWidget->SetOuter(this);
				mLoadingWidget->NativeConstruct();
			}
		}
	}

	void ULoadingScreenSubsystem::Deinitialize() {
		DetachLoadingStatusSink();

		if (mLoadingWidget != nullptr) {
			mLoadingWidget->NativeDestruct();
			mLoadingWidget.reset();
		}

		Engine::UGameInstanceSubsystem::Deinitialize();
	}

	void ULoadingScreenSubsystem::Tick(float DeltaTime) {
		Engine::UGameInstanceSubsystem::Tick(DeltaTime);

		if (mLoadingWidget != nullptr && mLoadingWidget->IsLoadingActive()) {
			mLoadingWidget->NativeTick(DeltaTime);
		}
	}

	void ULoadingScreenSubsystem::OnStage(std::string_view Stage, float Progress) {
		if (mLoadingWidget == nullptr || !mLoadingWidget->IsLoadingActive()) {
			return;
		}

		const float Clamped{std::isfinite(Progress) ? std::clamp(Progress, 0.0f, 1.0f) : 0.0f};
		const float Mapped{mProgressRangeMin + (mProgressRangeMax - mProgressRangeMin) * Clamped};
		mLoadingWidget->SetProgressPercent(Mapped, true);

		if (!Stage.empty()) {
			mLoadingWidget->SetStatusText(Core::FString{Stage});
		}
	}

	void ULoadingScreenSubsystem::OnFile(std::string_view Action, const std::filesystem::path& File) {
		if (mLoadingWidget == nullptr || !mLoadingWidget->IsLoadingActive()) {
			return;
		}

		const Core::FString FileName{Core::FilePath::ToGenericUtf8(File.filename())};

		if (!Action.empty() && !FileName.empty()) {
			mLoadingWidget->SetStatusText(Core::FString{Action} + " " + FileName);
		} else if (!FileName.empty()) {
			mLoadingWidget->SetStatusText("Loading " + FileName);
		}
	}

	void ULoadingScreenSubsystem::BeginFullScreenLoading(const Core::FString& Title, const Core::FString& Subtitle) {
		if (mLoadingWidget == nullptr) {
			Initialize();
		}

		if (mLoadingWidget != nullptr) {
			mLoadingWidget->ConfigureFullScreen(Title, Subtitle);
			mLoadingWidget->SetProgressPercent(0.10f, true);
		}
	}

	void ULoadingScreenSubsystem::BeginLoadingWithAsset(Asset::FAssetManager* Assets, const Core::FString& WidgetAssetPath, const Core::FString& Title, const Core::FString& Subtitle) {
		if (mLoadingWidget == nullptr) {
			Initialize();
		}

		if (mLoadingWidget != nullptr && Assets != nullptr && !WidgetAssetPath.empty()) {
			Core::FString Error{};
			const Engine::UWidgetAsset* Asset{Engine::LoadWidgetAsset(*Assets, Core::FilePath::FromUtf8(WidgetAssetPath), Error)};

			if (Asset != nullptr && mLoadingWidget->ConfigureFromWidgetAsset(Asset, Assets, Title, Subtitle)) {
				mLoadingWidget->SetProgressPercent(0.05f, true);

				return;
			}
		}

		BeginFullScreenLoading(Title, Subtitle);
	}

	void ULoadingScreenSubsystem::SetLoadingProgress(float Percent, const Core::FString& StatusText, bool Immediate) {
		if (mLoadingWidget == nullptr || !mLoadingWidget->IsLoadingActive()) {
			return;
		}

		mLoadingWidget->SetProgressPercent(Percent, Immediate);

		if (!StatusText.empty()) {
			mLoadingWidget->SetStatusText(StatusText);
		}
	}

	void ULoadingScreenSubsystem::SetProgressRange(float RangeMin, float RangeMax) {
		if (!std::isfinite(RangeMin) || !std::isfinite(RangeMax)) {
			return;
		}

		mProgressRangeMin = std::clamp(RangeMin, 0.0f, 1.0f);
		mProgressRangeMax = std::clamp(RangeMax, mProgressRangeMin, 1.0f);
	}

	void ULoadingScreenSubsystem::AttachLoadingStatusSink() {
		if (!mSinkAttached) {
			Core::LoadingStatus::SetSink(this);
			mSinkAttached = true;
		}
	}

	void ULoadingScreenSubsystem::DetachLoadingStatusSink() {
		if (mSinkAttached) {
			Core::LoadingStatus::SetSink(nullptr);
			mSinkAttached = false;
		}
	}

	void ULoadingScreenSubsystem::FinishLoadingWithFade(float FadeDurationSeconds) {
		DetachLoadingStatusSink();

		if (mLoadingWidget != nullptr && mLoadingWidget->IsLoadingActive()) {
			mLoadingWidget->SetProgressPercent(1.0f, true);
			mLoadingWidget->SetStatusText("Complete");
			mLoadingWidget->BeginFadeOut(FadeDurationSeconds);
		}
	}

	void ULoadingScreenSubsystem::HideLoadingImmediate() {
		DetachLoadingStatusSink();

		if (mLoadingWidget != nullptr) {
			mLoadingWidget->HideImmediate();
		}
	}

	bool ULoadingScreenSubsystem::IsLoadingScreenVisible() const {
		return mLoadingWidget != nullptr && mLoadingWidget->IsLoadingActive() && mLoadingWidget->IsRendered();
	}

	Engine::ULoadingScreenWidget* ULoadingScreenSubsystem::GetLoadingWidget() const {
		return mLoadingWidget.get();
	}

	void ULoadingScreenSubsystem::CollectLoadingDrawCommands(Engine::FWidgetDrawList& OutDrawList, const FVector2& ViewportSize) const {
		if (!IsLoadingScreenVisible() || ViewportSize.x <= 0.0f || ViewportSize.y <= 0.0f) {
			return;
		}

		const Engine::FWidgetRect FullViewport{0.0f, 0.0f, ViewportSize.x, ViewportSize.y};
		mLoadingWidget->CollectDrawCommands(FullViewport, 1.0f, LoadingScreenTopZOrder, OutDrawList);
	}

}
