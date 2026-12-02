#pragma once

#include "Editor/Widget/FEditorContextWidget.h"
#include "Engine/WorldPartition/FWorldPartitionTypes.h"
#include "WorldPartition/FWorldPartitionBuilder.h"

namespace Editor {

	class FPlayInEditorSession;

	// 에디터 격자 미리 보기, 수동 빌드 실행, PIE 런타임 셀 상태를 표시하는 월드 파티션 패널
	class FWorldPartitionWidget final : public Editor::FEditorContextWidget {
	public:
		FWorldPartitionWidget(Editor::FEditorContext* Context, Editor::FPlayInEditorSession* PlaySession);

	protected:
		void DrawContent(float DeltaTime) override;

	private:
		void DrawBuildToolbar(Editor::FEditorContext* Context);
		void DrawEditorGridView(Editor::FEditorContext* Context);
		void DrawRuntimeDebugView(Engine::UWorld* RuntimeWorld);

	private:
		Editor::FPlayInEditorSession* mPlaySession{};
		bool mHasSelectedCell{};
		Engine::FCellIndex mSelectedCell{};
		FVector2 mViewPan{};
		float mViewZoom{1.0f};
		Int32 mRuntimeFilterMode{};
		Editor::FWorldPartitionBuildReport mLastBuildReport{};
	};

}
