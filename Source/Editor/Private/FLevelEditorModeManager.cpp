#include "FLevelEditorModeManager.h"
#include "Editor/FEditorTabManager.h"

using namespace Editor;

FLevelEditorModeManager::FLevelEditorModeManager(FEditorContext* Context, FEditorTabManager& Tabs)
    : mTabs{Tabs},
      mLandscapeWidget{Context} {
}

void FLevelEditorModeManager::RegisterTabs(FEditorAssetCatalog& Catalog, FAssetThumbnailCache& Thumbnails) {
    mLandscapeWidget.SetAssetServices(Catalog, Thumbnails);
    mActiveMode = ELevelEditorMode::Select;
    mTabs.RegisterWidget("Landscape", "Landscape", mLandscapeWidget, EEditorDockRegion::Left, EEditorTabRole::ModePanel, true);
    mTabs.FindTab("Landscape")->SetIcon(EEditorIcon::Landscape);
    mTabs.FindTab("Landscape")->SetClosedHandler([this]() {
        ActivateMode(ELevelEditorMode::Select);
    });
    mTabs.SetDefaultVisible("Landscape", false);
}

ELevelEditorMode FLevelEditorModeManager::GetActiveMode() const {
    return mActiveMode;
}

void FLevelEditorModeManager::ActivateMode(ELevelEditorMode Mode) {
    if (mActiveMode != Mode) {
        mActiveMode = Mode;
        mLandscapeWidget.SetModeActive(Mode == ELevelEditorMode::Landscape);
    }

    if (Mode == ELevelEditorMode::Select) {
        mTabs.SetVisible("Landscape", false);

        return;
    }

    mTabs.FindTab("Landscape")->Open();
}

FLandscapeWidget& FLevelEditorModeManager::GetLandscapeWidget() {
    return mLandscapeWidget;
}
