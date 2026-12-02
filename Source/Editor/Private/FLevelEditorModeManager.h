/**
 * @file
 * @brief 레벨 편집기 모드 등록, 전환과 그리기를 관리하는 타입을 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Editor/Landscape/FLandscapeWidget.h"

namespace Editor {
    class FEditorContext;
    class FEditorTabManager;

    /** @brief 레벨 편집기에서 활성화할 작업 모드를 지정합니다. */
    enum class ELevelEditorMode {
        Select, ///< 일반 액터 선택 모드입니다.
        Landscape ///< 지형 생성 패널을 여는 모드입니다.
    };

    /** @brief 레벨 에디터 모드와 해당 도킹 탭의 가시성을 함께 관리합니다. */
    class FLevelEditorModeManager {
    public:
        /**
         * @brief 탭 관리자와 지형 도구를 연결합니다.
         * @param[in] Context 지형 편집 요청을 처리할 컨텍스트의 비소유 주소입니다.
         * @param[in] Tabs 모드 탭을 등록할 관리자입니다.
         */
        FLevelEditorModeManager(Editor::FEditorContext* Context, Editor::FEditorTabManager& Tabs);

    public:
        /**
         * @brief 지형 도구에 에셋 서비스를 연결하여 왼쪽 모드 패널로 등록합니다.
         * @param[in] Catalog 선택 가능한 높이맵을 조회할 카탈로그입니다.
         * @param[in] Thumbnails 높이맵 미리보기를 제공하는 캐시입니다.
         */
        void RegisterTabs(Editor::FEditorAssetCatalog& Catalog, Editor::FAssetThumbnailCache& Thumbnails);

        /**
         * @brief 마지막으로 활성화한 편집 모드를 조회합니다.
         * @return 현재 편집 모드입니다.
         */
        Editor::ELevelEditorMode GetActiveMode() const;
        /**
         * @brief 모드를 전환하고 지형 탭을 표시하거나 숨깁니다.
         * @param[in] Mode 전환할 레벨 편집 모드입니다.
         */
        void ActivateMode(Editor::ELevelEditorMode Mode);
        Editor::FLandscapeWidget& GetLandscapeWidget();

    private:
        Editor::FEditorTabManager& mTabs; ///< 모드 패널을 등록하고 표시하는 탭 관리자 참조입니다.
        Editor::FLandscapeWidget mLandscapeWidget; ///< 지형 모드가 표시하는 생성 설정 위젯입니다.
        Editor::ELevelEditorMode mActiveMode{Editor::ELevelEditorMode::Select}; ///< 현재 활성화한 레벨 편집 모드입니다.
    };
}
