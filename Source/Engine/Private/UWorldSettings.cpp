#include "Engine/UWorldSettings.h"

#include <algorithm>
#include <cmath>

namespace Engine {

	UWorldSettings::UWorldSettings() = default;

	UWorldSettings::~UWorldSettings() = default;

	void UWorldSettings::ResetToDefaults() {
		mGameModeOverride.clear();
		mDefaultPawnClass = "ACharacter";
		mPlayerControllerClass = "APlayerController";
		mHUDClass = "AGameHUD";
		mRespectGameInstancePawnSelection = true;
		mOverrideWorldGravity = false;
		mGlobalGravityZ = -9.81f;
		mEnableWorldBoundsChecks = false;
		mKillZ = -1000.0f;
		mTimeDilation = 1.0f;
		mDefaultTransitionMode = Engine::ELevelTransitionMode::Direct;
		mDefaultTargetMap.clear();
		mDefaultLoadingWidget.clear();
		mWorldPartitionEnabled = false;
		mWorldPartitionGridOrigin = {};
		mWorldPartitionCellSize = 128.0f;
		mWorldPartitionActivationRange = 256.0f;
		mWorldPartitionLoadRange = 384.0f;
		mWorldPartitionUnloadRange = 512.0f;
		mWorldPartitionStreamingBudgetMs = 3.0f;
		mWorldPartitionMaxConcurrentLoadJobs = 4;
	}

	const Core::FString& UWorldSettings::GetGameModeOverride() const {
		return mGameModeOverride;
	}

	bool UWorldSettings::SetGameModeOverride(const Core::FString& ClassName) {
		if (ClassName.find('\0') != Core::FString::npos) {
			return false;
		}

		mGameModeOverride = ClassName;

		return true;
	}

	const Core::FString& UWorldSettings::GetDefaultPawnClass() const {
		return mDefaultPawnClass;
	}

	bool UWorldSettings::SetDefaultPawnClass(const Core::FString& ClassName) {
		if (ClassName.find('\0') != Core::FString::npos) {
			return false;
		}

		mDefaultPawnClass = ClassName;

		return true;
	}

	const Core::FString& UWorldSettings::GetPlayerControllerClass() const {
		return mPlayerControllerClass;
	}

	bool UWorldSettings::SetPlayerControllerClass(const Core::FString& ClassName) {
		if (ClassName.find('\0') != Core::FString::npos) {
			return false;
		}

		mPlayerControllerClass = ClassName;

		return true;
	}

	const Core::FString& UWorldSettings::GetHUDClass() const {
		return mHUDClass;
	}

	bool UWorldSettings::SetHUDClass(const Core::FString& ClassName) {
		if (ClassName.find('\0') != Core::FString::npos) {
			return false;
		}

		mHUDClass = ClassName;

		return true;
	}

	bool UWorldSettings::ShouldRespectGameInstancePawnSelection() const {
		return mRespectGameInstancePawnSelection;
	}

	bool UWorldSettings::SetRespectGameInstancePawnSelection(bool RespectSelection) {
		mRespectGameInstancePawnSelection = RespectSelection;

		return true;
	}

	bool UWorldSettings::IsOverrideWorldGravity() const {
		return mOverrideWorldGravity;
	}

	bool UWorldSettings::SetOverrideWorldGravity(bool OverrideGravity) {
		mOverrideWorldGravity = OverrideGravity;

		return true;
	}

	float UWorldSettings::GetGlobalGravityZ() const {
		return mGlobalGravityZ;
	}

	bool UWorldSettings::SetGlobalGravityZ(float GravityZ) {
		if (!std::isfinite(GravityZ)) {
			return false;
		}

		mGlobalGravityZ = GravityZ;

		return true;
	}

	bool UWorldSettings::IsWorldBoundsChecksEnabled() const {
		return mEnableWorldBoundsChecks;
	}

	bool UWorldSettings::SetWorldBoundsChecksEnabled(bool Enabled) {
		mEnableWorldBoundsChecks = Enabled;

		return true;
	}

	float UWorldSettings::GetKillZ() const {
		return mKillZ;
	}

	bool UWorldSettings::SetKillZ(float KillZ) {
		if (!std::isfinite(KillZ)) {
			return false;
		}

		mKillZ = KillZ;

		return true;
	}

	float UWorldSettings::GetTimeDilation() const {
		return mTimeDilation;
	}

	bool UWorldSettings::SetTimeDilation(float TimeDilation) {
		if (!std::isfinite(TimeDilation)) {
			return false;
		}

		mTimeDilation = std::clamp(TimeDilation, 0.01f, 20.0f);

		return true;
	}

	Engine::ELevelTransitionMode UWorldSettings::GetDefaultTransitionMode() const {
		return mDefaultTransitionMode;
	}

	bool UWorldSettings::SetDefaultTransitionMode(Engine::ELevelTransitionMode Mode) {
		mDefaultTransitionMode = Mode;

		return true;
	}

	const Core::FString& UWorldSettings::GetDefaultTargetMap() const {
		return mDefaultTargetMap;
	}

	bool UWorldSettings::SetDefaultTargetMap(const Core::FString& ScenePath) {
		if (ScenePath.find('\0') != Core::FString::npos) {
			return false;
		}

		mDefaultTargetMap = ScenePath;

		return true;
	}

	const Core::FString& UWorldSettings::GetDefaultLoadingWidget() const {
		return mDefaultLoadingWidget;
	}

	bool UWorldSettings::SetDefaultLoadingWidget(const Core::FString& WidgetPath) {
		if (WidgetPath.find('\0') != Core::FString::npos) {
			return false;
		}

		mDefaultLoadingWidget = WidgetPath;

		return true;
	}

	Engine::FWorldPartitionSettings UWorldSettings::GetWorldPartitionSettings() const {
		Engine::FWorldPartitionSettings Settings{};
		Settings.mEnabled = mWorldPartitionEnabled;
		Settings.mGridOrigin = mWorldPartitionGridOrigin;
		Settings.mCellSize = mWorldPartitionCellSize;
		Settings.mActivationRange = mWorldPartitionActivationRange;
		Settings.mLoadRange = mWorldPartitionLoadRange;
		Settings.mUnloadRange = mWorldPartitionUnloadRange;
		Settings.mStreamingBudgetMs = mWorldPartitionStreamingBudgetMs;
		Settings.mMaxConcurrentLoadJobs = mWorldPartitionMaxConcurrentLoadJobs;

		return Settings;
	}

	void UWorldSettings::SetWorldPartitionSettings(const Engine::FWorldPartitionSettings& Settings) {
		SetWorldPartitionEnabled(Settings.mEnabled);
		SetWorldPartitionGridOrigin(Settings.mGridOrigin);
		SetWorldPartitionCellSize(Settings.mCellSize);
		SetWorldPartitionActivationRange(Settings.mActivationRange);
		SetWorldPartitionLoadRange(Settings.mLoadRange);
		SetWorldPartitionUnloadRange(Settings.mUnloadRange);
		SetWorldPartitionStreamingBudgetMs(Settings.mStreamingBudgetMs);
		SetWorldPartitionMaxConcurrentLoadJobs(Settings.mMaxConcurrentLoadJobs);
	}

	bool UWorldSettings::IsWorldPartitionEnabled() const {
		return mWorldPartitionEnabled;
	}

	bool UWorldSettings::SetWorldPartitionEnabled(bool Enabled) {
		mWorldPartitionEnabled = Enabled;

		return true;
	}

	const FVector& UWorldSettings::GetWorldPartitionGridOrigin() const {
		return mWorldPartitionGridOrigin;
	}

	bool UWorldSettings::SetWorldPartitionGridOrigin(const FVector& Origin) {
		if (!Origin.IsFinite()) {
			return false;
		}

		mWorldPartitionGridOrigin = Origin;

		return true;
	}

	float UWorldSettings::GetWorldPartitionCellSize() const {
		return mWorldPartitionCellSize;
	}

	bool UWorldSettings::SetWorldPartitionCellSize(float CellSize) {
		if (!std::isfinite(CellSize)) {
			return false;
		}

		mWorldPartitionCellSize = std::clamp(CellSize, 4.0f, 16384.0f);

		return true;
	}

	float UWorldSettings::GetWorldPartitionActivationRange() const {
		return mWorldPartitionActivationRange;
	}

	bool UWorldSettings::SetWorldPartitionActivationRange(float Range) {
		if (!std::isfinite(Range)) {
			return false;
		}

		mWorldPartitionActivationRange = std::clamp(Range, 4.0f, 100000.0f);

		if (mWorldPartitionLoadRange < mWorldPartitionActivationRange) {
			mWorldPartitionLoadRange = mWorldPartitionActivationRange;
		}

		if (mWorldPartitionUnloadRange <= mWorldPartitionLoadRange) {
			mWorldPartitionUnloadRange = mWorldPartitionLoadRange + std::max(8.0f, mWorldPartitionCellSize * 0.5f);
		}

		return true;
	}

	float UWorldSettings::GetWorldPartitionLoadRange() const {
		return mWorldPartitionLoadRange;
	}

	bool UWorldSettings::SetWorldPartitionLoadRange(float Range) {
		if (!std::isfinite(Range)) {
			return false;
		}

		mWorldPartitionLoadRange = std::clamp(Range, mWorldPartitionActivationRange, 120000.0f);

		if (mWorldPartitionUnloadRange <= mWorldPartitionLoadRange) {
			mWorldPartitionUnloadRange = mWorldPartitionLoadRange + std::max(8.0f, mWorldPartitionCellSize * 0.5f);
		}

		return true;
	}

	float UWorldSettings::GetWorldPartitionUnloadRange() const {
		return mWorldPartitionUnloadRange;
	}

	bool UWorldSettings::SetWorldPartitionUnloadRange(float Range) {
		if (!std::isfinite(Range)) {
			return false;
		}

		const float MinUnload{mWorldPartitionLoadRange + 1.0f};
		mWorldPartitionUnloadRange = std::clamp(Range, MinUnload, 150000.0f);

		return true;
	}

	float UWorldSettings::GetWorldPartitionStreamingBudgetMs() const {
		return mWorldPartitionStreamingBudgetMs;
	}

	bool UWorldSettings::SetWorldPartitionStreamingBudgetMs(float BudgetMs) {
		if (!std::isfinite(BudgetMs)) {
			return false;
		}

		mWorldPartitionStreamingBudgetMs = std::clamp(BudgetMs, 0.25f, 33.0f);

		return true;
	}

	Int32 UWorldSettings::GetWorldPartitionMaxConcurrentLoadJobs() const {
		return mWorldPartitionMaxConcurrentLoadJobs;
	}

	bool UWorldSettings::SetWorldPartitionMaxConcurrentLoadJobs(Int32 MaxJobs) {
		mWorldPartitionMaxConcurrentLoadJobs = std::clamp(MaxJobs, 1, 16);

		return true;
	}

}
