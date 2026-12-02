#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "Engine/AActor.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/ELevelTransitionMode.h"
#include "ALevelTransitionVolume.generated.h"

namespace Engine {

	class UBoxComponent;

	// 오버랩 시 다른 레벨이나 중간 전환 맵으로 이동을 요청하는 트리거 볼륨 액터
	UCLASS()
	class ALevelTransitionVolume final : public Engine::AActor {
		GENERATED_BODY()

	public:
		ALevelTransitionVolume();
		~ALevelTransitionVolume() override;

	public:
		bool InitializeDefaultComponents() override;
		void BeginPlay() override;
		void EndPlay() override;

		Engine::ELevelTransitionMode GetTransitionMode() const;
		bool SetTransitionMode(Engine::ELevelTransitionMode Mode);

		const Core::FString& GetTargetScenePath() const;
		bool SetTargetScenePath(const Core::FString& Path);

		const Core::FString& GetTargetPlayerStartTag() const;
		bool SetTargetPlayerStartTag(const Core::FString& Tag);

		bool IsPawnOnly() const;
		bool SetPawnOnly(bool PawnOnly);

		bool IsTransitionEnabled() const;
		bool SetTransitionEnabled(bool Enabled);

		const Core::FString& GetLoadingWidgetAssetPath() const;
		bool SetLoadingWidgetAssetPath(const Core::FString& Path);

		Engine::UBoxComponent* GetTriggerBox() const;

	private:
		void HandleBeginOverlap(Engine::UPrimitiveComponent* OverlappedComponent, Engine::AActor* OtherActor, Engine::UPrimitiveComponent* OtherComponent);

	private:
		// 바로 이동, 로딩창 이동, 중간 맵 이동 중 선택
		UPROPERTY(Edit, Serialize, Category = "Transition", Getter = GetTransitionMode, Setter = SetTransitionMode)
		Engine::ELevelTransitionMode mTransitionMode{Engine::ELevelTransitionMode::Direct};

		UPROPERTY(Edit, Serialize, Category = "Transition", Meta = (AssetType = "Scene", EmptyLabel = "None"), Getter = GetTargetScenePath, Setter = SetTargetScenePath)
		Core::FString mTargetScenePath{};

		UPROPERTY(Edit, Serialize, Category = "Transition", Getter = GetTargetPlayerStartTag, Setter = SetTargetPlayerStartTag)
		Core::FString mTargetPlayerStartTag{};

		UPROPERTY(Edit, Serialize, Category = "Transition", Getter = IsPawnOnly, Setter = SetPawnOnly)
		bool mPawnOnly{true};

		UPROPERTY(Edit, Serialize, Category = "Transition", Getter = IsTransitionEnabled, Setter = SetTransitionEnabled)
		bool mEnabled{true};

		UPROPERTY(Edit, Serialize, Category = "Loading UI", Meta = (AssetType = "Widget", EmptyLabel = "Default Loading Screen"), Getter = GetLoadingWidgetAssetPath, Setter = SetLoadingWidgetAssetPath)
		Core::FString mLoadingWidgetAssetPath{};

		CoreUObject::FDelegateHandle mOverlapHandle{};
		bool mTriggered{};
	};

}
