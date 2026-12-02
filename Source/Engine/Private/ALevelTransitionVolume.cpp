#include "Engine/ALevelTransitionVolume.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/APawn.h"
#include "Engine/Component/UBoxComponent.h"
#include "Engine/UWorld.h"
#include "Engine/UWorldSettings.h"

#include <cmath>
#include <utility>

namespace Engine {

	ALevelTransitionVolume::ALevelTransitionVolume() = default;

	ALevelTransitionVolume::~ALevelTransitionVolume() = default;

	bool ALevelTransitionVolume::InitializeDefaultComponents() {
		if (!GetComponents().empty()) {
			return false;
		}

		std::unique_ptr<Engine::UBoxComponent> TriggerBox{CoreUObject::NewObject<Engine::UBoxComponent>()};
		TriggerBox->SetName("TriggerBox");
		TriggerBox->SetBoxExtent({1.5f, 1.5f, 1.5f});
		TriggerBox->SetGenerateOverlapEvents(true);
		TriggerBox->SetHiddenInGame(true);
		TriggerBox->SetDrawOnlyIfSelected(false);
		TriggerBox->SetShapeColor({0.15f, 0.85f, 1.0f, 1.0f});

		return AddComponent(std::move(TriggerBox));
	}

	void ALevelTransitionVolume::BeginPlay() {
		Engine::AActor::BeginPlay();
		mTriggered = false;

		if (Engine::UBoxComponent* TriggerBox{GetTriggerBox()}) {
			mOverlapHandle = TriggerBox->GetOnComponentBeginOverlap().AddDynamic(this, &Engine::ALevelTransitionVolume::HandleBeginOverlap);
		}
	}

	void ALevelTransitionVolume::EndPlay() {
		if (mOverlapHandle != 0) {
			if (Engine::UBoxComponent* TriggerBox{GetTriggerBox()}) {
				TriggerBox->GetOnComponentBeginOverlap().Remove(mOverlapHandle);
			}

			mOverlapHandle = {};
		}

		mTriggered = false;
		Engine::AActor::EndPlay();
	}

	Engine::ELevelTransitionMode ALevelTransitionVolume::GetTransitionMode() const {
		return mTransitionMode;
	}

	bool ALevelTransitionVolume::SetTransitionMode(Engine::ELevelTransitionMode Mode) {
		mTransitionMode = Mode;

		return true;
	}

	const Core::FString& ALevelTransitionVolume::GetTargetScenePath() const {
		return mTargetScenePath;
	}

	bool ALevelTransitionVolume::SetTargetScenePath(const Core::FString& Path) {
		if (Path.find('\0') != Core::FString::npos) {
			return false;
		}

		mTargetScenePath = Path;

		return true;
	}

	const Core::FString& ALevelTransitionVolume::GetTargetPlayerStartTag() const {
		return mTargetPlayerStartTag;
	}

	bool ALevelTransitionVolume::SetTargetPlayerStartTag(const Core::FString& Tag) {
		if (Tag.find('\0') != Core::FString::npos) {
			return false;
		}

		mTargetPlayerStartTag = Tag;

		return true;
	}

	bool ALevelTransitionVolume::IsPawnOnly() const {
		return mPawnOnly;
	}

	bool ALevelTransitionVolume::SetPawnOnly(bool PawnOnly) {
		mPawnOnly = PawnOnly;

		return true;
	}

	bool ALevelTransitionVolume::IsTransitionEnabled() const {
		return mEnabled;
	}

	bool ALevelTransitionVolume::SetTransitionEnabled(bool Enabled) {
		mEnabled = Enabled;

		return true;
	}

	const Core::FString& ALevelTransitionVolume::GetLoadingWidgetAssetPath() const {
		return mLoadingWidgetAssetPath;
	}

	bool ALevelTransitionVolume::SetLoadingWidgetAssetPath(const Core::FString& Path) {
		if (Path.find('\0') != Core::FString::npos) {
			return false;
		}

		mLoadingWidgetAssetPath = Path;

		return true;
	}

	Engine::UBoxComponent* ALevelTransitionVolume::GetTriggerBox() const {
		for (const auto& Component : GetComponents()) {
			if (Engine::UBoxComponent* Box{CoreUObject::Cast<Engine::UBoxComponent>(Component.get())}) {
				return Box;
			}
		}

		return nullptr;
	}

	void ALevelTransitionVolume::HandleBeginOverlap(Engine::UPrimitiveComponent*, Engine::AActor* OtherActor, Engine::UPrimitiveComponent*) {
		if (!mEnabled || mTriggered || OtherActor == nullptr || OtherActor == this) {
			return;
		}

		Engine::UWorld* World{GetWorld()};

		if (World == nullptr) {
			return;
		}

		if (mPawnOnly && CoreUObject::Cast<Engine::APawn>(OtherActor) == nullptr && OtherActor != World->GetInputTarget()) {
			return;
		}

		bool Accepted{};
		const Engine::UWorldSettings* WorldSettings{World->GetWorldSettings()};
		const bool UseWorldDefaults{mTargetScenePath.empty() && WorldSettings != nullptr && !WorldSettings->GetDefaultTargetMap().empty()};
		const Core::FString EffectiveTarget{UseWorldDefaults ? WorldSettings->GetDefaultTargetMap() : mTargetScenePath};

		if (!EffectiveTarget.empty()) {
			Engine::FLevelTransitionRequest Request{};
			Request.mMode = UseWorldDefaults ? WorldSettings->GetDefaultTransitionMode() : mTransitionMode;
			Request.mTargetScenePath = EffectiveTarget;
			Request.mTargetPlayerStartTag = mTargetPlayerStartTag;
			Request.mLoadingWidgetAssetPath = mLoadingWidgetAssetPath;

			Accepted = World->RequestLevelTransitionWithConfig(Request);
		}

		if (Accepted) {
			mTriggered = true;
		}
	}

}
