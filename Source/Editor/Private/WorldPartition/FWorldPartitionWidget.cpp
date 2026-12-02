#include "WorldPartition/FWorldPartitionWidget.h"
#include "Core/FilePath.h"
#include "Editor/FEditorContext.h"
#include "Editor/FPlayInEditorSession.h"
#include "Engine/Engine.h"
#include "Engine/UWorld.h"
#include "Engine/UWorldSettings.h"
#include "Engine/WorldPartition/FWorldPartitionGrid.h"
#include "Engine/WorldPartition/FWorldPartitionManifest.h"
#include "Engine/WorldPartition/UWorldPartitionSubsystem.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace Editor {

	namespace {

		const char* BuildStatusLabel(Engine::EWorldPartitionBuildStatus Status) {
			switch (Status) {
				case Engine::EWorldPartitionBuildStatus::Disabled:
					return "Disabled";
				case Engine::EWorldPartitionBuildStatus::NotBuilt:
					return "Not Built";
				case Engine::EWorldPartitionBuildStatus::Dirty:
					return "Dirty (Rebuild Required)";
				case Engine::EWorldPartitionBuildStatus::Building:
					return "Building";
				case Engine::EWorldPartitionBuildStatus::Ready:
					return "Ready";
				case Engine::EWorldPartitionBuildStatus::Failed:
					return "Failed";
			}

			return "Unknown";
		}

		ImVec4 BuildStatusColor(Engine::EWorldPartitionBuildStatus Status) {
			switch (Status) {
				case Engine::EWorldPartitionBuildStatus::Ready:
					return ImVec4{0.35f, 0.85f, 0.45f, 1.0f};
				case Engine::EWorldPartitionBuildStatus::Dirty:
					return ImVec4{0.95f, 0.72f, 0.25f, 1.0f};
				case Engine::EWorldPartitionBuildStatus::Failed:
					return ImVec4{0.95f, 0.35f, 0.35f, 1.0f};
				default:
					return ImVec4{0.70f, 0.72f, 0.76f, 1.0f};
			}
		}

		const char* CellStateLabel(Engine::EWorldPartitionCellState State) {
			switch (State) {
				case Engine::EWorldPartitionCellState::Unloaded:
					return "Unloaded (Not in Memory)";
				case Engine::EWorldPartitionCellState::Loading:
					return "Loading";
				case Engine::EWorldPartitionCellState::Loaded:
					return "Loaded Only (In Memory)";
				case Engine::EWorldPartitionCellState::Activating:
					return "Activating";
				case Engine::EWorldPartitionCellState::Activated:
					return "Activated (In World)";
				case Engine::EWorldPartitionCellState::Deactivating:
					return "Deactivating";
				case Engine::EWorldPartitionCellState::Unloading:
					return "Unloading";
				case Engine::EWorldPartitionCellState::Failed:
					return "Failed";
			}

			return "Unknown";
		}

		ImU32 CellStateColor(Engine::EWorldPartitionCellState State) {
			switch (State) {
				case Engine::EWorldPartitionCellState::Unloaded:
					return IM_COL32(78, 84, 96, 175);
				case Engine::EWorldPartitionCellState::Loading:
					return IM_COL32(235, 200, 50, 220);
				case Engine::EWorldPartitionCellState::Loaded:
					return IM_COL32(65, 145, 240, 220);
				case Engine::EWorldPartitionCellState::Activated:
					return IM_COL32(60, 205, 95, 225);
				case Engine::EWorldPartitionCellState::Activating:
				case Engine::EWorldPartitionCellState::Deactivating:
				case Engine::EWorldPartitionCellState::Unloading:
					return IM_COL32(240, 145, 45, 220);
				case Engine::EWorldPartitionCellState::Failed:
					return IM_COL32(220, 60, 60, 225);
			}

			return IM_COL32(78, 84, 96, 175);
		}

		ImVec4 CellStateTextColor(Engine::EWorldPartitionCellState State) {
			switch (State) {
				case Engine::EWorldPartitionCellState::Activated:
					return ImVec4{0.35f, 0.90f, 0.45f, 1.0f};
				case Engine::EWorldPartitionCellState::Loaded:
					return ImVec4{0.35f, 0.68f, 1.0f, 1.0f};
				case Engine::EWorldPartitionCellState::Loading:
					return ImVec4{0.96f, 0.82f, 0.25f, 1.0f};
				case Engine::EWorldPartitionCellState::Failed:
					return ImVec4{0.96f, 0.35f, 0.35f, 1.0f};
				default:
					return ImVec4{0.68f, 0.72f, 0.78f, 1.0f};
			}
		}

		ImVec2 ProjectWorldXY(const ImVec2& Center, const FVector& Anchor, float PixelsPerMeter, float X, float Y) {
			return ImVec2{Center.x + (X - Anchor.x) * PixelsPerMeter, Center.y - (Y - Anchor.y) * PixelsPerMeter};
		}

		void DrawColorLegendDot(const char* Label, ImU32 Color) {
			const ImVec2 Cursor{ImGui::GetCursorScreenPos()};
			const float BoxSize{10.0f};
			ImGui::GetWindowDrawList()->AddRectFilled(ImVec2{Cursor.x, Cursor.y + 3.0f}, ImVec2{Cursor.x + BoxSize, Cursor.y + 3.0f + BoxSize}, Color, 2.0f);
			ImGui::Dummy(ImVec2{BoxSize + 2.0f, BoxSize});
			ImGui::SameLine(0.0f, 2.0f);
			ImGui::TextUnformatted(Label);
		}

		void DrawClippedCellLabel(ImDrawList* DrawList, const ImVec2& TopLeft, const ImVec2& BottomRight, const Engine::FCellIndex& Index, Uint32 ActorCount, bool IsLoading, float Progress) {
			const float CellWidth{BottomRight.x - TopLeft.x};
			const float CellHeight{BottomRight.y - TopLeft.y};

			if (CellWidth < 18.0f || CellHeight < 14.0f) {
				return;
			}

			char Label[48]{};

			if (CellWidth >= 52.0f && CellHeight >= 32.0f) {
				if (IsLoading) {
					std::snprintf(Label, sizeof(Label), "(%d,%d)\n%.0f%%", Index.X, Index.Y, Progress * 100.0f);
				} else {
					std::snprintf(Label, sizeof(Label), "(%d,%d)\n%u", Index.X, Index.Y, ActorCount);
				}
			} else if (IsLoading) {
				std::snprintf(Label, sizeof(Label), "%.0f%%", Progress * 100.0f);
			} else {
				std::snprintf(Label, sizeof(Label), "%u", ActorCount);
			}

			DrawList->PushClipRect(TopLeft, BottomRight, true);
			DrawList->AddText(ImVec2{TopLeft.x + 3.0f, TopLeft.y + 2.0f}, IM_COL32(248, 250, 255, 255), Label);
			DrawList->PopClipRect();
		}

	}

	FWorldPartitionWidget::FWorldPartitionWidget(Editor::FEditorContext* Context, Editor::FPlayInEditorSession* PlaySession)
		: FEditorContextWidget{Context, "WorldPartition"},
		  mPlaySession{PlaySession} {
	}

	void FWorldPartitionWidget::DrawContent(float) {
		Editor::FEditorContext* Context{GetEditorContext()};

		if (Context == nullptr || Context->GetWorld() == nullptr) {
			ImGui::TextDisabled("No active world");

			return;
		}

		const bool PlayActive{mPlaySession != nullptr && mPlaySession->IsActive()};
		Engine::UWorld* RuntimeWorld{PlayActive && Context->GetEngine() != nullptr ? Context->GetEngine()->GetWorld(mPlaySession->GetWorldHandle()) : nullptr};

		if (RuntimeWorld != nullptr) {
			DrawRuntimeDebugView(RuntimeWorld);

			return;
		}

		DrawBuildToolbar(Context);
		ImGui::Separator();
		DrawEditorGridView(Context);
	}

	void FWorldPartitionWidget::DrawBuildToolbar(Editor::FEditorContext* Context) {
		Engine::UWorld* World{Context->GetWorld()};
		Engine::UWorldSettings* Settings{World != nullptr ? World->GetWorldSettings() : nullptr};

		if (Settings == nullptr) {
			return;
		}

		const auto& Build{Context->GetWorldPartitionCache().GetBuildSnapshot(*Context)};
		const Engine::FWorldPartitionManifest& Manifest{Build.mManifest};
		const Engine::EWorldPartitionBuildStatus Status{Build.mStatus};

		ImGui::TextUnformatted("Status: ");
		ImGui::SameLine();
		ImGui::TextColored(BuildStatusColor(Status), "%s", BuildStatusLabel(Status));

		const bool CanBuild{Settings->IsWorldPartitionEnabled() && Context->CanEditWorld()};
		ImGui::SameLine();
		ImGui::BeginDisabled(!CanBuild);

		if (ImGui::Button("Build World Partition")) {
			if (Context->GetScenePath().empty()) {
				mLastBuildReport = {};
				mLastBuildReport.mError = "Save the scene before building World Partition.";
				Context->AddLog(mLastBuildReport.mError);
			} else {
				bool Saved{true};

				if (Context->IsSceneDirty()) {
					Saved = Context->SaveScene(Context->GetScenePath());
				}

				if (Saved) {
					const Engine::FWorldContext* WorldContext{Context->GetEngine() != nullptr ? Context->GetEngine()->GetWorldContext(Context->GetWorldHandle()) : nullptr};

					if (WorldContext != nullptr) {
						Editor::FWorldPartitionBuilder::BuildPartition(*WorldContext, Context->GetScenePath(), Settings->GetWorldPartitionSettings(), mLastBuildReport);
						Context->GetWorldPartitionCache().InvalidateBuildStatus();

						if (mLastBuildReport.mSucceeded) {
							Context->AddLog("World Partition built: " + std::to_string(mLastBuildReport.mGeneratedCellCount) + " cells (" + std::to_string(mLastBuildReport.mSpatialActorCount) + " spatial, " + std::to_string(mLastBuildReport.mPersistentActorCount) + " persistent)");
						} else if (!mLastBuildReport.mError.empty()) {
							Context->AddLog("World Partition build failed: " + mLastBuildReport.mError);
						}
					}
				}
			}
		}

		ImGui::EndDisabled();

		if (!Manifest.mBuildId.empty()) {
			ImGui::TextDisabled("Last Build: %s | Cells: %u | Persistent: %u | Spatial: %u",
				Manifest.mBuildId.c_str(), static_cast<unsigned>(Manifest.mCells.size()),
				Manifest.mPersistentActorCount, Manifest.mSpatialActorCount);
		}

		if (!Context->GetScenePath().empty()) {
			const Core::FString OutputDir{Core::FilePath::ToGenericUtf8(Engine::FWorldPartitionManifest::GetGeneratedDirectory(Context->GetScenePath()))};
			ImGui::TextDisabled("Output: %s", OutputDir.c_str());
		}

		if (!mLastBuildReport.mError.empty()) {
			ImGui::TextColored(ImVec4{0.95f, 0.35f, 0.35f, 1.0f}, "Error: %s", mLastBuildReport.mError.c_str());
		}

		if (!mLastBuildReport.mWarnings.empty() && ImGui::CollapsingHeader("Build Warnings")) {
			for (const Core::FString& Warning : mLastBuildReport.mWarnings) {
				ImGui::TextColored(ImVec4{0.95f, 0.78f, 0.30f, 1.0f}, "- %s", Warning.c_str());
			}
		}
	}

	void FWorldPartitionWidget::DrawEditorGridView(Editor::FEditorContext* Context) {
		Engine::UWorld* World{Context->GetWorld()};
		const Engine::UWorldSettings* WorldSettings{World != nullptr ? World->GetWorldSettings() : nullptr};

		if (World == nullptr || WorldSettings == nullptr) {
			return;
		}

		const Engine::FWorldPartitionSettings Settings{WorldSettings->GetWorldPartitionSettings()};
		const auto& Preview{Context->GetWorldPartitionCache().GetGridSnapshot(*Context)};
		const auto& Descriptors{Preview.mDescriptors};
		const auto& Grid{Preview.mGrid};

		ImGui::Text("Grid Origin: (%.1f, %.1f) | Cell Size: %.1fm | Cells: %u",
			Settings.mGridOrigin.x, Settings.mGridOrigin.y, Settings.mCellSize, static_cast<unsigned>(Grid.GetCells().size()));
		ImGui::TextDisabled("Start Play (Alt+P) or Simulate (Alt+S) to inspect live Activated / Loaded / Unloaded cells.");

		const ImVec2 CanvasSize{std::max(ImGui::GetContentRegionAvail().x, 120.0f), 250.0f};

		if (ImGui::SmallButton("Fit All")) {
			if (!Grid.GetCells().empty()) {
				float MinX{std::numeric_limits<float>::max()};
				float MinY{std::numeric_limits<float>::max()};
				float MaxX{std::numeric_limits<float>::lowest()};
				float MaxY{std::numeric_limits<float>::lowest()};

				for (const auto& Entry : Grid.GetCells()) {
					MinX = std::min(MinX, Entry.second.mBounds.mMinimum.x);
					MinY = std::min(MinY, Entry.second.mBounds.mMinimum.y);
					MaxX = std::max(MaxX, Entry.second.mBounds.mMaximum.x);
					MaxY = std::max(MaxY, Entry.second.mBounds.mMaximum.y);
				}

				const float SpanX{std::max(MaxX - MinX, Settings.mCellSize)};
				const float SpanY{std::max(MaxY - MinY, Settings.mCellSize)};
				const float BasePixels{44.0f / std::max(Settings.mCellSize, 4.0f)};
				const float TargetPixels{std::min((CanvasSize.x - 24.0f) / SpanX, (CanvasSize.y - 24.0f) / SpanY)};
				mViewZoom = std::clamp(TargetPixels / BasePixels, 0.15f, 8.0f);
				const float MidX{(MinX + MaxX) * 0.5f};
				const float MidY{(MinY + MaxY) * 0.5f};
				mViewPan = {-(MidX - Settings.mGridOrigin.x) * (BasePixels * mViewZoom), (MidY - Settings.mGridOrigin.y) * (BasePixels * mViewZoom)};
			}
		}

		ImGui::SameLine();

		if (ImGui::SmallButton("Reset View")) {
			mViewPan = {};
			mViewZoom = 1.0f;
		}

		const ImVec2 CanvasMin{ImGui::GetCursorScreenPos()};
		const ImVec2 CanvasMax{CanvasMin.x + CanvasSize.x, CanvasMin.y + CanvasSize.y};
		ImDrawList* DrawList{ImGui::GetWindowDrawList()};

		DrawList->AddRectFilled(CanvasMin, CanvasMax, IM_COL32(22, 25, 32, 255));
		DrawList->AddRect(CanvasMin, CanvasMax, IM_COL32(75, 82, 95, 255));

		ImGui::InvisibleButton("##WorldPartitionEditorGrid", CanvasSize, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		const bool Hovered{ImGui::IsItemHovered()};

		if (Hovered) {
			const float Wheel{ImGui::GetIO().MouseWheel};

			if (Wheel != 0.0f) {
				mViewZoom = std::clamp(mViewZoom * (Wheel > 0.0f ? 1.15f : 0.87f), 0.15f, 8.0f);
			}

			if (ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
				const ImVec2 Delta{ImGui::GetIO().MouseDelta};
				mViewPan.x += Delta.x;
				mViewPan.y += Delta.y;
			}
		}

		const float PixelsPerMeter{(44.0f / std::max(Settings.mCellSize, 4.0f)) * mViewZoom};
		const ImVec2 Center{CanvasMin.x + CanvasSize.x * 0.5f + mViewPan.x, CanvasMin.y + CanvasSize.y * 0.5f + mViewPan.y};
		const Engine::FWorldPartitionCellDesc* HoveredCell{};

		DrawList->PushClipRect(CanvasMin, CanvasMax, true);

		for (const auto& Entry : Grid.GetCells()) {
			const Engine::FWorldPartitionCellDesc& Cell{Entry.second};
			const FBox GridBounds{Engine::FWorldPartitionGrid::ComputeCellBounds(Cell.mIndex, Settings.mGridOrigin, Settings.mCellSize)};
			const ImVec2 TopLeft{ProjectWorldXY(Center, Settings.mGridOrigin, PixelsPerMeter, GridBounds.mMinimum.x, GridBounds.mMaximum.y)};
			const ImVec2 BottomRight{ProjectWorldXY(Center, Settings.mGridOrigin, PixelsPerMeter, GridBounds.mMaximum.x, GridBounds.mMinimum.y)};
			const bool Selected{mHasSelectedCell && mSelectedCell == Cell.mIndex};
			const ImU32 FillColor{Selected ? IM_COL32(75, 165, 240, 215) : IM_COL32(55, 115, 175, 165)};

			DrawList->AddRectFilled(TopLeft, BottomRight, FillColor);
			DrawList->AddRect(TopLeft, BottomRight, Selected ? IM_COL32(255, 230, 90, 255) : IM_COL32(140, 170, 210, 220), 0.0f, 0, Selected ? 2.0f : 1.0f);
			DrawClippedCellLabel(DrawList, TopLeft, BottomRight, Cell.mIndex, Cell.mActorCount, false, 0.0f);

			if (Hovered) {
				const ImVec2 Mouse{ImGui::GetIO().MousePos};

				if (Mouse.x >= TopLeft.x && Mouse.x <= BottomRight.x && Mouse.y >= TopLeft.y && Mouse.y <= BottomRight.y) {
					HoveredCell = &Cell;

					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
						mSelectedCell = Cell.mIndex;
						mHasSelectedCell = true;
					}
				}
			}
		}

		DrawList->PopClipRect();

		if (HoveredCell != nullptr) {
			ImGui::SetTooltip("Cell (%d, %d)\nActors: %u\nBounds: [%.0f, %.0f] .. [%.0f, %.0f]",
				HoveredCell->mIndex.X, HoveredCell->mIndex.Y, HoveredCell->mActorCount,
				HoveredCell->mBounds.mMinimum.x, HoveredCell->mBounds.mMinimum.y,
				HoveredCell->mBounds.mMaximum.x, HoveredCell->mBounds.mMaximum.y);
		}

		if (mHasSelectedCell) {
			if (const Engine::FWorldPartitionCellDesc* Cell{Grid.FindCell(mSelectedCell)}) {
				ImGui::Separator();
				ImGui::Text("Selected Cell (%d, %d) | Actors: %u", Cell->mIndex.X, Cell->mIndex.Y, Cell->mActorCount);
				ImGui::TextDisabled("Bounds: [%.1f, %.1f] .. [%.1f, %.1f]",
					Cell->mBounds.mMinimum.x, Cell->mBounds.mMinimum.y,
					Cell->mBounds.mMaximum.x, Cell->mBounds.mMaximum.y);

				if (ImGui::BeginChild("##SelectedCellActors", ImVec2{0.0f, 120.0f}, ImGuiChildFlags_Borders)) {
					for (const Engine::FWorldPartitionActorDesc& Desc : Descriptors) {
						if (Desc.mIsSpatiallyLoaded && Desc.mOwnerCell == mSelectedCell) {
							ImGui::Text("%s (%s)", Desc.mActorName.c_str(), Desc.mClassName.c_str());
						}
					}
				}

				ImGui::EndChild();
			}
		}
	}

	void FWorldPartitionWidget::DrawRuntimeDebugView(Engine::UWorld* RuntimeWorld) {
		Engine::UWorldPartitionSubsystem* Partition{RuntimeWorld->GetSubsystem<Engine::UWorldPartitionSubsystem>()};

		if (Partition == nullptr || !Partition->IsPartitionActive()) {
			ImGui::TextDisabled("World Partition is not active in this PIE session.");

			return;
		}

		const Engine::UWorldPartitionSubsystem::FRuntimeStats Stats{Partition->GetRuntimeStats()};
		const Engine::FWorldPartitionSettings& Settings{Partition->GetManifest().mSettings};
		const ImVec2 CanvasSize{std::max(ImGui::GetContentRegionAvail().x, 120.0f), 250.0f};
		const FVector Anchor{!Partition->GetStreamingSources().empty() ? Partition->GetStreamingSources().front().mPosition : Settings.mGridOrigin};

		bool Paused{Partition->IsStreamingPaused()};

		if (ImGui::Checkbox("Pause Streaming", &Paused)) {
			Partition->SetStreamingPaused(Paused);
		}

		ImGui::SameLine();

		if (ImGui::SmallButton("Fit All")) {
			if (!Partition->GetRuntimeCells().empty()) {
				float MinX{std::numeric_limits<float>::max()};
				float MinY{std::numeric_limits<float>::max()};
				float MaxX{std::numeric_limits<float>::lowest()};
				float MaxY{std::numeric_limits<float>::lowest()};

				for (const auto& Entry : Partition->GetRuntimeCells()) {
					MinX = std::min(MinX, Entry.second.mDesc.mBounds.mMinimum.x);
					MinY = std::min(MinY, Entry.second.mDesc.mBounds.mMinimum.y);
					MaxX = std::max(MaxX, Entry.second.mDesc.mBounds.mMaximum.x);
					MaxY = std::max(MaxY, Entry.second.mDesc.mBounds.mMaximum.y);
				}

				const float SpanX{std::max(MaxX - MinX, Settings.mCellSize)};
				const float SpanY{std::max(MaxY - MinY, Settings.mCellSize)};
				const float BasePixels{44.0f / std::max(Settings.mCellSize, 4.0f)};
				const float TargetPixels{std::min((CanvasSize.x - 24.0f) / SpanX, (CanvasSize.y - 24.0f) / SpanY)};
				mViewZoom = std::clamp(TargetPixels / BasePixels, 0.15f, 8.0f);
				const float MidX{(MinX + MaxX) * 0.5f};
				const float MidY{(MinY + MaxY) * 0.5f};
				mViewPan = {-(MidX - Anchor.x) * (BasePixels * mViewZoom), (MidY - Anchor.y) * (BasePixels * mViewZoom)};
			}
		}

		ImGui::SameLine();

		if (ImGui::SmallButton("Reset View")) {
			mViewPan = {};
			mViewZoom = 1.0f;
		}

		// 상태별 색상 범례를 캔버스 바로 위에 표시
		DrawColorLegendDot("Activated", CellStateColor(Engine::EWorldPartitionCellState::Activated));
		ImGui::SameLine(0.0f, 10.0f);
		DrawColorLegendDot("Loaded Only", CellStateColor(Engine::EWorldPartitionCellState::Loaded));
		ImGui::SameLine(0.0f, 10.0f);
		DrawColorLegendDot("Loading", CellStateColor(Engine::EWorldPartitionCellState::Loading));
		ImGui::SameLine(0.0f, 10.0f);
		DrawColorLegendDot("Unloaded", CellStateColor(Engine::EWorldPartitionCellState::Unloaded));

		ImGui::TextColored(CellStateTextColor(Engine::EWorldPartitionCellState::Activated), "Activated: %u", Stats.mActivatedCells);
		ImGui::SameLine(0.0f, 10.0f);
		ImGui::TextColored(CellStateTextColor(Engine::EWorldPartitionCellState::Loaded), "Loaded Only: %u", Stats.mLoadedCells);
		ImGui::SameLine(0.0f, 10.0f);
		ImGui::TextColored(CellStateTextColor(Engine::EWorldPartitionCellState::Loading), "Loading: %u", Stats.mLoadingCells);
		ImGui::SameLine(0.0f, 10.0f);
		ImGui::TextColored(CellStateTextColor(Engine::EWorldPartitionCellState::Unloaded), "Unloaded: %u", Stats.mUnloadedCells);

		ImGui::TextDisabled("Total Cells: %u | Active Cell Actors: %u | Pending Jobs: %u | Streaming: %.3f ms | F8: Eject/Possess",
			Stats.mTotalCells, Stats.mActiveActors, Stats.mPendingJobs, Stats.mLastStreamingTimeMs);

		const ImVec2 CanvasMin{ImGui::GetCursorScreenPos()};
		const ImVec2 CanvasMax{CanvasMin.x + CanvasSize.x, CanvasMin.y + CanvasSize.y};
		ImDrawList* DrawList{ImGui::GetWindowDrawList()};

		DrawList->AddRectFilled(CanvasMin, CanvasMax, IM_COL32(20, 22, 28, 255));
		DrawList->AddRect(CanvasMin, CanvasMax, IM_COL32(75, 82, 95, 255));

		ImGui::InvisibleButton("##WorldPartitionRuntimeGrid", CanvasSize, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
		const bool Hovered{ImGui::IsItemHovered()};

		if (Hovered) {
			const float Wheel{ImGui::GetIO().MouseWheel};

			if (Wheel != 0.0f) {
				mViewZoom = std::clamp(mViewZoom * (Wheel > 0.0f ? 1.15f : 0.87f), 0.15f, 8.0f);
			}

			if (ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
				const ImVec2 Delta{ImGui::GetIO().MouseDelta};
				mViewPan.x += Delta.x;
				mViewPan.y += Delta.y;
			}
		}

		const float PixelsPerMeter{(44.0f / std::max(Settings.mCellSize, 4.0f)) * mViewZoom};
		const ImVec2 Center{CanvasMin.x + CanvasSize.x * 0.5f + mViewPan.x, CanvasMin.y + CanvasSize.y * 0.5f + mViewPan.y};
		const Engine::UWorldPartitionSubsystem::FRuntimeCell* HoveredCell{};

		DrawList->PushClipRect(CanvasMin, CanvasMax, true);

		for (const auto& Entry : Partition->GetRuntimeCells()) {
			const Engine::UWorldPartitionSubsystem::FRuntimeCell& Cell{Entry.second};
			const FBox GridBounds{Engine::FWorldPartitionGrid::ComputeCellBounds(Cell.mDesc.mIndex, Settings.mGridOrigin, Settings.mCellSize)};
			const ImVec2 TopLeft{ProjectWorldXY(Center, Anchor, PixelsPerMeter, GridBounds.mMinimum.x, GridBounds.mMaximum.y)};
			const ImVec2 BottomRight{ProjectWorldXY(Center, Anchor, PixelsPerMeter, GridBounds.mMaximum.x, GridBounds.mMinimum.y)};
			const bool Selected{mHasSelectedCell && mSelectedCell == Cell.mDesc.mIndex};

			DrawList->AddRectFilled(TopLeft, BottomRight, CellStateColor(Cell.mState));
			DrawList->AddRect(TopLeft, BottomRight, Selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(36, 40, 50, 230), 0.0f, 0, Selected ? 2.0f : 1.0f);
			DrawClippedCellLabel(DrawList, TopLeft, BottomRight, Cell.mDesc.mIndex, Cell.mDesc.mActorCount, Cell.mState == Engine::EWorldPartitionCellState::Loading, Cell.mLoadProgress);

			if (Hovered) {
				const ImVec2 Mouse{ImGui::GetIO().MousePos};

				if (Mouse.x >= TopLeft.x && Mouse.x <= BottomRight.x && Mouse.y >= TopLeft.y && Mouse.y <= BottomRight.y) {
					HoveredCell = &Cell;

					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
						mSelectedCell = Cell.mDesc.mIndex;
						mHasSelectedCell = true;
					}
				}
			}
		}

		// 스트리밍 소스 위치와 활성화·로드·언로드 반경 원 표시
		for (const Engine::FStreamingSource& Source : Partition->GetStreamingSources()) {
			if (!Source.mEnabled) {
				continue;
			}

			const ImVec2 Pos{ProjectWorldXY(Center, Anchor, PixelsPerMeter, Source.mPosition.x, Source.mPosition.y)};
			DrawList->AddCircle(Pos, Source.mUnloadRange * PixelsPerMeter, IM_COL32(180, 180, 195, 120), 48, 1.0f);
			DrawList->AddCircle(Pos, Source.mLoadRange * PixelsPerMeter, IM_COL32(80, 165, 250, 185), 48, 1.3f);
			DrawList->AddCircle(Pos, Source.mActivationRange * PixelsPerMeter, IM_COL32(80, 235, 115, 220), 48, 1.6f);
			DrawList->AddCircleFilled(Pos, 4.5f, IM_COL32(255, 240, 80, 255));
		}

		DrawList->PopClipRect();

		if (HoveredCell != nullptr) {
			const float DistMeters{std::sqrt(Engine::FWorldPartitionGrid::ComputeDistanceSquaredXY(Anchor, HoveredCell->mDesc.mBounds))};
			ImGui::SetTooltip("Cell (%d, %d)\nState: %s\nActors: %u\nDistance: %.1fm",
				HoveredCell->mDesc.mIndex.X, HoveredCell->mDesc.mIndex.Y,
				CellStateLabel(HoveredCell->mState), HoveredCell->mDesc.mActorCount, DistMeters);
		}

		if (mHasSelectedCell) {
			const Core::TMap<Engine::FCellIndex, Engine::UWorldPartitionSubsystem::FRuntimeCell, Engine::FCellIndexHash>::const_iterator Found{Partition->GetRuntimeCells().find(mSelectedCell)};

			if (Found != Partition->GetRuntimeCells().end()) {
				const Engine::UWorldPartitionSubsystem::FRuntimeCell& Cell{Found->second};
				ImGui::Separator();
				ImGui::Text("Selected Cell (%d, %d) | ", Cell.mDesc.mIndex.X, Cell.mDesc.mIndex.Y);
				ImGui::SameLine(0.0f, 0.0f);
				ImGui::TextColored(CellStateTextColor(Cell.mState), "%s", CellStateLabel(Cell.mState));
				ImGui::SameLine(0.0f, 10.0f);
				ImGui::Text("Actors: %u", Cell.mDesc.mActorCount);

				if (!Cell.mError.empty()) {
					ImGui::TextColored(ImVec4{0.95f, 0.35f, 0.35f, 1.0f}, "Failure: %s", Cell.mError.c_str());
				}

				if (ImGui::SmallButton("Force Load")) {
					Partition->ForceLoadCell(mSelectedCell);
				}

				ImGui::SameLine();

				if (ImGui::SmallButton("Force Unload")) {
					Partition->ForceUnloadCell(mSelectedCell, false);
				}

				ImGui::SameLine();

				if (ImGui::SmallButton("Clear Override")) {
					Partition->ClearCellOverrides(mSelectedCell);
				}
			}
		}

		// 활성·로드 전용·언로드 셀 목록을 한눈에 필터링해 조회
		ImGui::Separator();
		const char* FilterLabels[]{"All", "Activated", "Loaded Only", "Loading", "Unloaded"};

		for (Int32 Mode{}; Mode < 5; ++Mode) {
			if (Mode > 0) {
				ImGui::SameLine(0.0f, 4.0f);
			}

			const bool ActiveFilter{mRuntimeFilterMode == Mode};

			if (ActiveFilter) {
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.25f, 0.45f, 0.72f, 1.0f});
			}

			if (ImGui::SmallButton(FilterLabels[Mode])) {
				mRuntimeFilterMode = Mode;
			}

			if (ActiveFilter) {
				ImGui::PopStyleColor();
			}
		}

		if (ImGui::BeginTable("##RuntimeCellStateTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2{0.0f, 150.0f})) {
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("Cell", ImGuiTableColumnFlags_WidthFixed, 68.0f);
			ImGui::TableSetupColumn("State", ImGuiTableColumnFlags_WidthStretch, 0.55f);
			ImGui::TableSetupColumn("Actors", ImGuiTableColumnFlags_WidthFixed, 52.0f);
			ImGui::TableSetupColumn("Dist (m)", ImGuiTableColumnFlags_WidthFixed, 68.0f);
			ImGui::TableHeadersRow();

			Core::TArray<const Engine::UWorldPartitionSubsystem::FRuntimeCell*> Filtered{};
			Filtered.reserve(Partition->GetRuntimeCells().size());

			for (const auto& Entry : Partition->GetRuntimeCells()) {
				const Engine::UWorldPartitionSubsystem::FRuntimeCell& Cell{Entry.second};

				if (mRuntimeFilterMode == 1 && Cell.mState != Engine::EWorldPartitionCellState::Activated) {
					continue;
				}

				if (mRuntimeFilterMode == 2 && Cell.mState != Engine::EWorldPartitionCellState::Loaded) {
					continue;
				}

				if (mRuntimeFilterMode == 3 && Cell.mState != Engine::EWorldPartitionCellState::Loading) {
					continue;
				}

				if (mRuntimeFilterMode == 4 && Cell.mState != Engine::EWorldPartitionCellState::Unloaded) {
					continue;
				}

				Filtered.push_back(&Cell);
			}

			std::sort(Filtered.begin(), Filtered.end(), [&Anchor](const Engine::UWorldPartitionSubsystem::FRuntimeCell* Left, const Engine::UWorldPartitionSubsystem::FRuntimeCell* Right) {
				const float LeftDist{Engine::FWorldPartitionGrid::ComputeDistanceSquaredXY(Anchor, Left->mDesc.mBounds)};
				const float RightDist{Engine::FWorldPartitionGrid::ComputeDistanceSquaredXY(Anchor, Right->mDesc.mBounds)};

				return LeftDist < RightDist;
			});

			for (const Engine::UWorldPartitionSubsystem::FRuntimeCell* Cell : Filtered) {
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0);
				char CellId[32]{};
				std::snprintf(CellId, sizeof(CellId), "(%d, %d)", Cell->mDesc.mIndex.X, Cell->mDesc.mIndex.Y);
				const bool Selected{mHasSelectedCell && mSelectedCell == Cell->mDesc.mIndex};

				if (ImGui::Selectable(CellId, Selected, ImGuiSelectableFlags_SpanAllColumns)) {
					mSelectedCell = Cell->mDesc.mIndex;
					mHasSelectedCell = true;
				}

				ImGui::TableSetColumnIndex(1);
				ImGui::TextColored(CellStateTextColor(Cell->mState), "%s", CellStateLabel(Cell->mState));

				ImGui::TableSetColumnIndex(2);
				ImGui::Text("%u", Cell->mDesc.mActorCount);

				ImGui::TableSetColumnIndex(3);
				const float DistMeters{std::sqrt(Engine::FWorldPartitionGrid::ComputeDistanceSquaredXY(Anchor, Cell->mDesc.mBounds))};
				ImGui::Text("%.1f", DistMeters);
			}

			ImGui::EndTable();
		}
	}

}
