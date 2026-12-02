#pragma once

#include "Core/Types.h"
#include "Editor/FAssetPicker.h"
#include "Editor/Widget/FEditorContextWidget.h"

namespace Editor {

	class FAssetThumbnailCache;
	class FEditorAssetCatalog;

	// 현재 월드의 게임 모드, 중력, 시간 배속, 기본 전환 설정을 편집하는 World Settings 패널 위젯
	class FWorldSettingsWidget final : public Editor::FEditorContextWidget {
	public:
		explicit FWorldSettingsWidget(Editor::FEditorContext* Context);
		~FWorldSettingsWidget() override;

	public:
		void SetAssetCatalog(const Editor::FEditorAssetCatalog* AssetCatalog);
		void SetAssetServices(Editor::FEditorAssetCatalog* AssetCatalog, Editor::FAssetThumbnailCache* Thumbnails);

	private:
		void DrawContent(float DeltaTime) override;

	private:
		const Editor::FEditorAssetCatalog* mAssetCatalog{};
		Editor::FEditorAssetCatalog* mMutableAssetCatalog{};
		Editor::FAssetThumbnailCache* mThumbnails{};
		Editor::FAssetPicker mLoadingWidgetPicker{};
		Core::TStaticArray<char, 128> mFilterBuffer{};
	};

}
