#pragma once

#include "Core/LoadingStatus.h"
#include "Core/Math/FVector2.h"
#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "Engine/Subsystem/UGameInstanceSubsystem.h"

#include <memory>

#include "ULoadingScreenSubsystem.generated.h"

namespace Asset {
	class FAssetManager;
}

namespace Engine {

	class ULoadingScreenWidget;
	struct FWidgetDrawList;

	// 게임 인스턴스 수명 동안 로딩창 위젯과 진행률 수신을 관리하는 서브시스템
	UCLASS()
	class ULoadingScreenSubsystem final : public Engine::UGameInstanceSubsystem, public Core::LoadingStatus::ISink {
		GENERATED_BODY()

	public:
		ULoadingScreenSubsystem();
		~ULoadingScreenSubsystem() override;

	public:
		void Initialize() override;
		void Deinitialize() override;
		void Tick(float DeltaTime) override;

		// 로딩 상태 수신 인터페이스 구현
		void OnStage(std::string_view Stage, float Progress) override;
		void OnFile(std::string_view Action, const std::filesystem::path& File) override;

		void BeginFullScreenLoading(const Core::FString& Title, const Core::FString& Subtitle);
		void BeginLoadingWithAsset(Asset::FAssetManager* Assets, const Core::FString& WidgetAssetPath, const Core::FString& Title, const Core::FString& Subtitle);
		void SetLoadingProgress(float Percent, const Core::FString& StatusText, bool Immediate);
		void SetProgressRange(float RangeMin, float RangeMax);

		void AttachLoadingStatusSink();
		void DetachLoadingStatusSink();

		void FinishLoadingWithFade(float FadeDurationSeconds = 0.25f);
		void HideLoadingImmediate();

		bool IsLoadingScreenVisible() const;
		Engine::ULoadingScreenWidget* GetLoadingWidget() const;

		// 활성 로딩창 위젯을 최상단 ZOrder로 드로우 리스트에 수집
		void CollectLoadingDrawCommands(Engine::FWidgetDrawList& OutDrawList, const FVector2& ViewportSize) const;

	private:
		std::unique_ptr<Engine::ULoadingScreenWidget> mLoadingWidget{};
		float mProgressRangeMin{0.35f};
		float mProgressRangeMax{0.92f};
		bool mSinkAttached{};
	};

}
