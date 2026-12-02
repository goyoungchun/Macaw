#include "Engine/UGameInstance.h"
#include "Engine/UWorld.h"

namespace Engine {

	UGameInstance::UGameInstance() = default;

	UGameInstance::~UGameInstance() {
		Shutdown();
	}

	void UGameInstance::Init() {
		if (mInitialized) {
			return;
		}

		mInitialized = true;
		mSubsystems.Initialize(*this, Engine::UGameInstanceSubsystem::StaticClass());
	}

	void UGameInstance::Shutdown() {
		if (!mInitialized) {
			return;
		}

		mSubsystems.Deinitialize();
		mCurrentWorld = nullptr;
		mInitialized = false;
	}

	void UGameInstance::Tick(float DeltaTime) {
		if (!mInitialized) {
			return;
		}

		mSubsystems.TickGameInstanceSubsystems(DeltaTime);
	}

	void UGameInstance::OnWorldChanged(Engine::UWorld* PreviousWorld, Engine::UWorld* NextWorld) {
		mCurrentWorld = NextWorld;

		if (!mInitialized) {
			return;
		}

		mSubsystems.NotifyWorldChanged(PreviousWorld, NextWorld);
	}

	Engine::UWorld* UGameInstance::GetWorld() const {
		return mCurrentWorld;
	}

	void UGameInstance::SetCurrentWorld(Engine::UWorld* World) {
		mCurrentWorld = World;
	}

	bool UGameInstance::IsInitialized() const {
		return mInitialized;
	}

	const Core::FString& UGameInstance::GetSelectedPlayerPawnClassName() const {
		return mSelectedPlayerPawnClassName;
	}

	bool UGameInstance::SetSelectedPlayerPawnClassName(const Core::FString& ClassName) {
		if (ClassName.find('\0') != Core::FString::npos) {
			return false;
		}

		mSelectedPlayerPawnClassName = ClassName;

		return true;
	}

	const Core::FString& UGameInstance::GetPlayerStartTagOverride() const {
		return mPlayerStartTagOverride;
	}

	bool UGameInstance::SetPlayerStartTagOverride(const Core::FString& Tag) {
		if (Tag.find('\0') != Core::FString::npos) {
			return false;
		}

		mPlayerStartTagOverride = Tag;

		return true;
	}

	bool UGameInstance::SetSessionValue(const Core::FString& Key, const Core::FString& Value) {
		if (Key.empty() || Key.find('\0') != Core::FString::npos || Value.find('\0') != Core::FString::npos) {
			return false;
		}

		mSessionValues[Key] = Value;

		return true;
	}

	bool UGameInstance::TryGetSessionValue(const Core::FString& Key, Core::FString& OutValue) const {
		const Core::TMap<Core::FString, Core::FString>::const_iterator Found{mSessionValues.find(Key)};

		if (Found == mSessionValues.end()) {
			return false;
		}

		OutValue = Found->second;

		return true;
	}

	void UGameInstance::RemoveSessionValue(const Core::FString& Key) {
		mSessionValues.erase(Key);
	}

	void UGameInstance::ClearSessionValues() {
		mSessionValues.clear();
	}

}
