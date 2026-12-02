#pragma once

#include "FAssetEditorToolkit.h"

#include <memory>

namespace Asset {
	class FAssetManager;
}

namespace Engine {
	class UWidgetAsset;
	struct FWidgetNodeData;
}

namespace Editor {

	class FEditorAssetCatalog;
	class FEditorContext;

	// UI 위젯 에셋의 계층 트리, 실시간 캔버스 미리보기, 속성 편집을 제공하는 에셋 에디터 툴킷
	class FWidgetEditorToolkit final : public Editor::FAssetEditorToolkit {
	public:
		FWidgetEditorToolkit(Editor::FEditorContext& Context, const std::filesystem::path& Path, Editor::FEditorAssetCatalog& Catalog, Editor::FMessageBox& Messages);
		~FWidgetEditorToolkit() override;

	public:
		bool Open(Engine::UWidgetAsset& Asset, Core::FString& Error);
		void CloseRetired(const std::filesystem::path& Absolute) override;
		std::optional<Editor::FMessageBox::FSavePrompt> GetClosePrompt() override;

	private:
		void UpdateEditor(float DeltaTime) override;
		void HandleCommands() override;
		bool RequestClose();
		bool Save();
		bool Reload(Core::FString& Error);
		void UpdateTitle();
		void MarkDirty();

		void BuildLayout(Uint32 DockSpace);
		void DrawToolbar();
		void DrawHierarchy();
		void DrawCanvasPreview();
		void DrawDetails();

		void AddDefaultNode(Uint8 NodeTypeValue);
		Engine::FWidgetNodeData* GetSelectedNode();

	private:
		Editor::FEditorContext& mContext;
		Asset::FAssetManager& mAssets;
		Editor::FEditorAssetCatalog& mCatalog;
		Editor::FMessageBox& mMessages;
		std::unique_ptr<Engine::UWidgetAsset> mWorkingCopy{};
		Int32 mSelectedIndex{-1};
		float mPreviewProgress{0.65f};
		bool mUsePreviewProgress{true};
		bool mDirty{};
		Core::FString mError{};
	};

}
