#pragma once

#include "Core/Math/FRotator.h"
#include "Core/Math/FTransform.h"
#include "Core/Math/FVector.h"
#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AActor.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "ATeleportVolume.generated.h"

namespace Engine {

	class UBoxComponent;

	// 같은 맵 내에서 원거리 목적지 셀을 먼저 로드한 뒤 플레이어나 차량을 순간이동시키는 볼륨 액터
	UCLASS()
	class ATeleportVolume final : public Engine::AActor {
		GENERATED_BODY()

	public:
		ATeleportVolume();
		~ATeleportVolume() override;

	public:
		bool InitializeDefaultComponents() override;
		void BeginPlay() override;
		void Tick(float DeltaTime) override;
		void EndPlay() override;

		const Core::FString& GetTargetPlayerStartTag() const;
		bool SetTargetPlayerStartTag(const Core::FString& Tag);

		const Core::FString& GetTargetActorName() const;
		bool SetTargetActorName(const Core::FString& Name);

		const FVector& GetTargetLocation() const;
		bool SetTargetLocation(const FVector& Location);

		const FRotator& GetTargetRotation() const;
		bool SetTargetRotation(const FRotator& Rotation);

		float GetArrivalZOffset() const;
		bool SetArrivalZOffset(float Offset);

		bool ShouldApplyTargetRotation() const;
		bool SetApplyTargetRotation(bool Apply);

		bool ShouldResetVelocity() const;
		bool SetResetVelocity(bool Reset);

		bool IsPawnOnly() const;
		bool SetPawnOnly(bool PawnOnly);

		bool IsTeleportEnabled() const;
		bool SetTeleportEnabled(bool Enabled);

		float GetCooldownSeconds() const;
		bool SetCooldownSeconds(float Seconds);

		bool ShouldUseLoadingScreen() const;
		bool SetUseLoadingScreen(bool UseLoadingScreen);

		const Core::FString& GetLoadingWidgetAssetPath() const;
		bool SetLoadingWidgetAssetPath(const Core::FString& Path);

		Engine::UBoxComponent* GetTriggerBox() const;

		// 양방향 포탈 도착 직후 재진입을 막기 위해 도착 볼륨의 쿨다운을 설정
		void NotifyIncomingArrival();

	private:
		void HandleBeginOverlap(Engine::UPrimitiveComponent* OverlappedComponent, Engine::AActor* OtherActor, Engine::UPrimitiveComponent* OtherComponent);
		bool ResolveDestination(FTransform& OutTransform, Engine::ATeleportVolume*& OutTargetVolume) const;
		void ResetActorMotion(Engine::AActor& TargetActor) const;
		void CompletePendingTeleport();
		void CancelPendingTeleport();

	private:
		UPROPERTY(Edit, Serialize, Category = "Teleport", Getter = GetTargetPlayerStartTag, Setter = SetTargetPlayerStartTag)
		Core::FString mTargetPlayerStartTag{};

		UPROPERTY(Edit, Serialize, Category = "Teleport", Getter = GetTargetActorName, Setter = SetTargetActorName)
		Core::FString mTargetActorName{};

		UPROPERTY(Edit, Serialize, Category = "Teleport", Getter = GetTargetLocation, Setter = SetTargetLocation)
		FVector mTargetLocation{};

		UPROPERTY(Edit, Serialize, Category = "Teleport", Getter = GetTargetRotation, Setter = SetTargetRotation)
		FRotator mTargetRotation{};

		UPROPERTY(Edit, Serialize, Category = "Teleport", Getter = GetArrivalZOffset, Setter = SetArrivalZOffset)
		float mArrivalZOffset{0.5f};

		UPROPERTY(Edit, Serialize, Category = "Teleport", Getter = ShouldApplyTargetRotation, Setter = SetApplyTargetRotation)
		bool mApplyTargetRotation{true};

		UPROPERTY(Edit, Serialize, Category = "Teleport", Getter = ShouldResetVelocity, Setter = SetResetVelocity)
		bool mResetVelocity{true};

		UPROPERTY(Edit, Serialize, Category = "Teleport", Getter = IsPawnOnly, Setter = SetPawnOnly)
		bool mPawnOnly{true};

		UPROPERTY(Edit, Serialize, Category = "Teleport", Getter = IsTeleportEnabled, Setter = SetTeleportEnabled)
		bool mEnabled{true};

		UPROPERTY(Edit, Serialize, Category = "Teleport", Getter = GetCooldownSeconds, Setter = SetCooldownSeconds)
		float mCooldownSeconds{2.0f};

		UPROPERTY(Edit, Serialize, Category = "Loading UI", Getter = ShouldUseLoadingScreen, Setter = SetUseLoadingScreen)
		bool mUseLoadingScreen{true};

		UPROPERTY(Edit, Serialize, Category = "Loading UI", Meta = (AssetType = "Widget", EmptyLabel = "Default Loading Screen"), Getter = GetLoadingWidgetAssetPath, Setter = SetLoadingWidgetAssetPath)
		Core::FString mLoadingWidgetAssetPath{};

		CoreUObject::FDelegateHandle mOverlapHandle{};
		float mCooldownRemaining{};
		bool mTeleportInProgress{};
		float mPendingElapsed{};
		CoreUObject::TObjectRef<Engine::AActor> mPendingActor{};
		CoreUObject::TObjectRef<Engine::ATeleportVolume> mPendingTargetVolume{};
		FTransform mPendingTransform{};
		Core::FString mPendingSourceName{};
		Core::FString mGraceSourceName{};
		float mGraceSourceRemaining{};
		float mCellsReadyElapsed{};
		Uint32 mArrivalSettleFrames{};
		bool mPendingUsedLoadingScreen{};
	};

}
