#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "Engine/UI/UUserWidget.h"
#include "ULoadingScreenWidget.generated.h"

namespace Asset {
	class FAssetManager;
}

namespace Engine {

	class UCanvasPanel;
	class UImage;
	class UProgressBar;
	class UTextBlock;
	class UWidgetAsset;

	// 로딩창 표시 레이아웃 형태
	enum class ELoadingScreenLayout : Uint8 {
		FullScreen,
		BottomOverlay
	};

	// 맵 전환 시 진행률 프로그레스 바와 상태 문구를 표시하는 로딩 UI 위젯
	UCLASS()
	class ULoadingScreenWidget : public Engine::UUserWidget {
		GENERATED_BODY()

	public:
		ULoadingScreenWidget();
		~ULoadingScreenWidget() override;

	public:
		void NativeConstruct() override;
		void NativeTick(float DeltaTime) override;

		void ConfigureFullScreen(const Core::FString& Title, const Core::FString& Subtitle);
		void ConfigureBottomOverlay(const Core::FString& Title, const Core::FString& Subtitle);
		bool ConfigureFromWidgetAsset(const Engine::UWidgetAsset* Asset, Asset::FAssetManager* Assets, const Core::FString& Title, const Core::FString& Subtitle);
		void CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const override;

		void SetTitleText(const Core::FString& Title);
		void SetStatusText(const Core::FString& Status);
		void SetProgressPercent(float Percent, bool Immediate);

		void BeginFadeOut(float DurationSeconds);
		void HideImmediate();

		bool IsLoadingActive() const;
		bool IsFadingOut() const;
		Engine::UProgressBar* GetProgressBar() const;

	private:
		void BuildWidgetTree();
		void ApplyLayout(Engine::ELoadingScreenLayout Layout);
		void UpdatePercentLabel();

	private:
		Engine::UCanvasPanel* mRootCanvas{};
		Engine::UImage* mBackdrop{};
		Engine::UImage* mAccentLine{};
		Engine::UTextBlock* mTitleText{};
		Engine::UTextBlock* mStatusText{};
		Engine::UTextBlock* mPercentText{};
		Engine::UProgressBar* mProgressBar{};

		// 사용자 위젯 에셋으로 교체했을 때 소유하는 런타임 위젯 인스턴스
		std::unique_ptr<Engine::UUserWidget> mCustomWidget{};
		Engine::UTextBlock* mActiveTitleText{};
		Engine::UTextBlock* mActiveStatusText{};
		Engine::UTextBlock* mActivePercentText{};
		Engine::UProgressBar* mActiveProgressBar{};

		Engine::ELoadingScreenLayout mLayout{Engine::ELoadingScreenLayout::FullScreen};
		bool mActive{};
		bool mFadingOut{};
		float mFadeDuration{0.25f};
		float mFadeElapsed{};
	};

}
