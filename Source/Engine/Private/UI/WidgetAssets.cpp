#include "Engine/UI/WidgetAssets.h"
#include "Asset/FAssetManager.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UI/UWidgetAsset.h"

namespace Engine {

	bool RegisterWidgetAssetTypes(Asset::FAssetManager& Assets) {
		Asset::FAssetTypeHandler Handler{};

		Handler.mClass = Engine::UWidgetAsset::StaticClass();
		Handler.mDefaultName = "Widget";
		Handler.mInitialize = [](CoreUObject::UObject& Object) {
			static_cast<Engine::UWidgetAsset&>(Object).InitializeDefaultLoadingScreen();
		};

		return Assets.RegisterAssetType(Asset::EAssetType::Widget, std::move(Handler));
	}

	Engine::UWidgetAsset* LoadWidgetAsset(Asset::FAssetManager& Assets, const std::filesystem::path& Path, Core::FString& Error) {
		return CoreUObject::Cast<Engine::UWidgetAsset>(Assets.LoadRegisteredAsset(Path, Asset::EAssetType::Widget, Error));
	}

	Engine::UWidgetAsset* CreateWidgetAsset(Asset::FAssetManager& Assets, const std::filesystem::path& Directory, const Core::FString& Name, std::filesystem::path& Path, Core::FString& Error) {
		return CoreUObject::Cast<Engine::UWidgetAsset>(Assets.CreateRegisteredAsset(Directory, Name, Asset::EAssetType::Widget, Path, Error));
	}

}
