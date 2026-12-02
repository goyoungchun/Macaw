#include "Editor/Landscape/FLandscapeWidget.h"
#include "EditorStyle.h"
#include "Editor/FEditorContext.h"
#include "Asset/UTexture2D.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/FHitProxy.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "Engine/FViewportInput.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/FLandscapeInfo.h"
#include "Engine/Landscape/ULandscapeSubsystem.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <span>
#include <imgui.h>
#include <imgui_internal.h>

namespace Editor {
    namespace {
        struct FPaletteTool {
            const char* mLabel{};
            EEditorIcon mIcon{};
            bool mEnabled{};
        };

        constexpr FPaletteTool ManageTools[]{
            {"New", EEditorIcon::Add, true},
            {"Import", EEditorIcon::Folder, true},
            {"Select", EEditorIcon::Select},
            {"Add", EEditorIcon::Grid},
            {"Delete", EEditorIcon::Cut},
            {"Move", EEditorIcon::Translate},
            {"Resize", EEditorIcon::Scale},
            {"Splines", EEditorIcon::Cinematics},
            {"Blueprint", EEditorIcon::Details}
        };

        constexpr FPaletteTool SculptTools[]{
            {"Sculpt", EEditorIcon::Landscape, true},
            {"Erase", EEditorIcon::Eraser},
            {"Smooth", EEditorIcon::PaintBrush},
            {"Flatten", EEditorIcon::SurfaceSnap},
            {"Ramp", EEditorIcon::Scale},
            {"Erosion", EEditorIcon::Fog},
            {"Hydro", EEditorIcon::PaintBucket},
            {"Noise", EEditorIcon::ParticleSystem},
            {"Visibility", EEditorIcon::Visible},
            {"Mirror", EEditorIcon::Compare},
            {"Copy", EEditorIcon::Copy},
            {"Select", EEditorIcon::Marquee}
        };

        constexpr FPaletteTool PaintTools[]{
            {"Paint", EEditorIcon::PaintBrush},
            {"Smooth", EEditorIcon::PaintBucket},
            {"Flatten", EEditorIcon::SurfaceSnap},
            {"Noise", EEditorIcon::ParticleSystem},
            {"Select", EEditorIcon::Marquee}
        };

        Index_t DrawPalette(const char* Id, std::span<const FPaletteTool> Tools, Index_t Selected) {
            const float Available{ImGui::GetContentRegionAvail().x};
            const float FontSize{ImGui::GetFontSize()};
            const float Gap{ImGui::GetStyle().ItemInnerSpacing.x};
            const float Height{3.25f * FontSize};
            const float IconSize{1.25f * FontSize};
            const float MinimumWidth{3.5f * FontSize};
            const Index_t Columns{std::clamp<Index_t>(static_cast<Index_t>(std::max(1.0f, std::floor((Available + Gap) / (MinimumWidth + Gap)))), 1, Tools.size())};
            const float Width{std::clamp((Available - Gap * static_cast<float>(Columns - 1)) / static_cast<float>(Columns), 1.0f, FontSize * 5.5f)};
            Index_t Pressed{Tools.size()};
            ImGui::PushID(Id);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{});

            for (Index_t Index{}; Index < Tools.size(); ++Index) {
                const auto& Tool{Tools[Index]};
                if (Index % Columns != 0) {
                    ImGui::SameLine(0.0f, Gap);
                }

                ImGui::PushID(Tool.mLabel);
                ImGui::BeginDisabled(!Tool.mEnabled);
                if (EditorStyle::Button("##Tool", {Width, Height}, Selected == Index)) {
                    Pressed = Index;
                }

                if (ImGui::IsItemVisible()) {
                    const ImVec2 Minimum{ImGui::GetItemRectMin()};
                    const ImVec2 Maximum{ImGui::GetItemRectMax()};
                    const ImU32 Color{ImGui::GetColorU32(ImGuiCol_Text)};
                    const ImVec2 TextSize{ImGui::CalcTextSize(Tool.mLabel)};
                    const float TextLeft{Minimum.x + std::max(Gap * 0.5f, (Width - TextSize.x) * 0.5f)};
                    const float TextRight{Maximum.x - Gap * 0.5f};
                    auto* DrawList{ImGui::GetWindowDrawList()};
                    DrawList->PushClipRect(Minimum, Maximum, true);
                    EditorStyle::DrawIcon(DrawList, Tool.mIcon, {Minimum.x + (Width - IconSize) * 0.5f, Minimum.y + FontSize * 0.35f}, IconSize, Color);
                    ImGui::RenderTextEllipsis(DrawList, {TextLeft, Maximum.y - FontSize * 1.35f}, {TextRight, Maximum.y}, TextRight, Tool.mLabel, nullptr, &TextSize);
                    DrawList->PopClipRect();
                }

                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
                    ImGui::SetTooltip("%s%s", Tool.mLabel, Tool.mEnabled ? "" : " (not implemented)");
                }
                ImGui::PopID();
            }

            ImGui::PopStyleColor();
            ImGui::PopID();
            return Pressed;
        }

        bool DrawSection(const char* Label) {
            ImGui::PushStyleColor(ImGuiCol_Header, ImGui::GetStyleColorVec4(ImGuiCol_TableHeaderBg));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
            const bool Expanded{ImGui::CollapsingHeader(Label, ImGuiTreeNodeFlags_DefaultOpen)};
            ImGui::PopStyleColor(3);

            return Expanded;
        }

        bool BeginSettings(const char* Id) {
            if (!ImGui::BeginTable(Id, 2, ImGuiTableFlags_BordersInner | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                return false;
            }

            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.44f);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.56f);
            return true;
        }

        void BeginSetting(const char* Name) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextWrapped("%s", Name);
            ImGui::TableSetColumnIndex(1);
            ImGui::SetNextItemWidth(-1.0f);
        }

        void DrawFixedCombo(const char* Id, const char* Value) {
            int Selected{};
            const char* Options[]{Value};
            ImGui::Combo(Id, &Selected, Options, 1);
        }

        bool DrawPanelAction(const char* Label) {
            const float Available{std::max(1.0f, ImGui::GetContentRegionAvail().x)};
            const float Width{std::min(Available, std::max(ImGui::GetFontSize() * 6.0f, ImGui::CalcTextSize(Label).x + ImGui::GetStyle().FramePadding.x * 2.0f))};
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + Available - Width);

            return EditorStyle::Button(Label, {Width, 0.0f});
        }

        void DrawFloatSetting(const char* Name, const char* Id, float& Value, float Minimum, float Maximum, const char* Format) {
            BeginSetting(Name);
            ImGui::SliderFloat(Id, &Value, Minimum, Maximum, Format, ImGuiSliderFlags_AlwaysClamp);
        }
    }

    FLandscapeWidget::FLandscapeWidget(Editor::FEditorContext* Context)
		: Editor::FEditorContextWidget{Context, "Landscape"} {
    }

    FLandscapeWidget::~FLandscapeWidget() = default;

    void FLandscapeWidget::SetAssetServices(Editor::FEditorAssetCatalog& Catalog, Editor::FAssetThumbnailCache& Thumbnails) {
        mAssetCatalog = &Catalog;
        mThumbnails = &Thumbnails;
    }

    void FLandscapeWidget::SetModeActive(bool Active) {
        FinishStroke();
        ClearBrush();
        mModeActive = Active;

        if (!Active) {
            return;
        }

        auto* Context{GetEditorContext()};
        if (auto* Landscape{ResolveLandscape(Context->GetSelectedActor())}) {
            SetTarget(Landscape);
        } else if (GetTarget() == nullptr) {
            const auto* World{Context->GetWorld()};
            if (World == nullptr) {
                return;
            }

            for (const auto* Level : World->GetActiveLevels()) {
                if (Level == nullptr) {
                    continue;
                }

                for (const auto& Actor : Level->GetActors()) {
                    auto* Candidate{CoreUObject::Cast<Engine::ALandscape>(Actor.get())};
                    if (Candidate != nullptr && !Candidate->IsPendingDestroy()) {
                        SetTarget(Candidate);

                        return;
                    }
                }
            }
        }
    }

    bool FLandscapeWidget::IsSculptActive(const Editor::FEditorContext& Context) const {
        return mModeActive && mMode == EMode::Sculpt && &Context == GetEditorContext() && Context.CanEditWorld();
    }

    void FLandscapeWidget::InputSculpt(const Engine::FSceneViewport& Viewport, const Engine::FViewportInput& Input, const Engine::FHitProxy& Hit, const FVector& HitPoint, float DeltaTime) {
        if (mStrokeViewport != nullptr && mStrokeViewport != &Viewport) {
            return;
        }

        if (Input.mAlt || Input.mControl || Input.mRightDown || Input.mMiddleDown) {
            ReleaseViewport(&Viewport);

            return;
        }

        if (mStrokeViewport == &Viewport && (Input.mLeftReleased || !Input.mLeftDown || !Input.mFocused)) {
            FinishStroke();
        }

        auto* Context{GetEditorContext()};
        auto* Target{GetTarget()};
        auto* Tile{Input.mHovered ? CoreUObject::Cast<Engine::ULandscapeComponent>(Context->ResolveObject(Hit.mObject)) : nullptr};
        FMatrix Inverse{};
        if (Target == nullptr || Tile == nullptr || ResolveLandscape(Tile->GetOwner()) != Target || !Tile->GetWorldMatrix().TryInverse(Inverse)) {
            if (mBrushViewport == &Viewport) {
                ClearBrush();
            }
            mHasLastGrid = false;

            return;
        }

        const Uint32 Samples{Tile->GetHeightmapRegion().mSamplesPerSide};
        if (Samples < 2) {
            return;
        }

        constexpr float QuadSize{Engine::LandscapeQuadSize.GetBase()};
        const float Quads{static_cast<float>(Samples - 1)};
        const FVector Local{Inverse.TransformPosition(HitPoint)};
        const FVector2 Grid{static_cast<float>(Tile->GetTileX()) * Quads + Local.x / QuadSize, static_cast<float>(Tile->GetTileY()) * Quads + Local.y / QuadSize};
        mBrushViewport = &Viewport;
        mBrushTile = CoreUObject::MakeObjectRef(Tile);
        mBrushGrid = Grid;
        mLower = Input.mFast;

        if (mStrokeViewport == nullptr && Input.mLeftPressed && Input.mFocused) {
            mSceneEditToken = Context->BeginSceneEdit();
            if (mSceneEditToken != 0) {
                mStrokeViewport = &Viewport;
                mStrokeTarget = CoreUObject::MakeObjectRef(Target);
            }
        }

        if (mStrokeTarget.Get() != Target) {
            return;
        }

        constexpr Index_t MaxDabs{128};
        const float Radius{mRadius / QuadSize};
        const FVector2 Travel{mHasLastGrid ? Grid - mLastGrid : FVector2{}};
        const float Spacing{std::max(0.5f, Radius * 0.25f)};
        const float Steps{std::ceil(Travel.Length() / Spacing)};
        const Index_t Dabs{Steps <= static_cast<float>(MaxDabs) ? static_cast<Index_t>(std::max(1.0f, Steps)) : 1u};
        Core::TStaticArray<FVector2, MaxDabs> Centers{};
        for (Index_t Index{}; Index < Dabs; ++Index) {
            Centers[Index] = Grid - Travel * (1.0f - static_cast<float>(Index + 1) / static_cast<float>(Dabs));
        }

        const float Seconds{std::clamp(DeltaTime, Input.mLeftPressed ? 1.0f / 120.0f : 0.0f, 0.1f)};
        const float Amount{(mLower ? -mStrength : mStrength) * Seconds / static_cast<float>(Dabs)};
        Context->SculptLandscape(*Target, *Tile, std::span{Centers.data(), Dabs}, Radius, mFalloff, Amount);
        mLastGrid = Grid;
        mHasLastGrid = true;
    }

    void FLandscapeWidget::DrawBrush(const Engine::FSceneViewport& Viewport, Engine::FPrimitiveDrawInterface& DrawInterface) const {
        const auto* Target{GetTarget()};
        const auto* Tile{mBrushTile.Get()};
        if (mBrushViewport != &Viewport || Target == nullptr || Tile == nullptr || ResolveLandscape(Tile->GetOwner()) != Target) {
            return;
        }

        const Uint32 Samples{Tile->GetHeightmapRegion().mSamplesPerSide};
        if (Samples < 2) {
            return;
        }

        constexpr Int32 Segments{64};
        constexpr float AngleStep{2.0f * std::numbers::pi_v<float> / Segments};
        constexpr float QuadSize{Engine::LandscapeQuadSize.GetBase()};
        const float Radius{mRadius / QuadSize};
        const FVector Color{mLower ? FVector{1.0f, 0.38f, 0.24f} : FVector{0.35f, 0.9f, 0.8f}};
        FVector Previous{};
        bool PreviousValid{};

        for (Int32 Segment{}; Segment <= Segments; ++Segment) {
            const float Angle{AngleStep * Segment};
            const FVector2 Grid{mBrushGrid.x + std::cos(Angle) * Radius, mBrushGrid.y + std::sin(Angle) * Radius};
            FVector Point{};
            const bool Valid{GetBrushPoint(*Target, Samples - 1, Grid, Point)};
            if (Valid && PreviousValid) {
                DrawInterface.DrawLine(Previous, Point, Color, true, 2.0f, 1.0f, false);
            }
            Previous = Point;
            PreviousValid = Valid;
        }
    }

    void FLandscapeWidget::ReleaseViewport(const Engine::FSceneViewport* Viewport) {
        if (mStrokeViewport == Viewport && mSceneEditToken != 0) {
            FinishStroke();
        }
        if (mBrushViewport == Viewport) {
            ClearBrush();
        }
    }

    void FLandscapeWidget::DrawContent(float) {
        DrawModeSelector();
        ImGui::Spacing();

        ImGui::PushID(static_cast<int>(mMode));
        if (ImGui::BeginChild("LandscapePanel", {}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoSavedSettings)) {
            switch (mMode) {
            case EMode::Manage:
                DrawManage();
                break;
            case EMode::Sculpt:
                DrawSculpt();
                break;
            case EMode::Paint:
                DrawPaint();
                break;
            }
        }
        ImGui::EndChild();
        ImGui::PopID();
    }

    void FLandscapeWidget::DrawModeSelector() {
        constexpr const char* Labels[]{"Manage", "Sculpt", "Paint"};
        constexpr EMode Modes[]{EMode::Manage, EMode::Sculpt, EMode::Paint};
        const float Available{std::max(0.0f, ImGui::GetContentRegionAvail().x)};
        const float Gap{std::min(ImGui::GetStyle().ItemInnerSpacing.x, Available * 0.05f)};
        const float Width{std::clamp(std::floor((Available - Gap * 2.0f) / 3.0f), 1.0f, ImGui::GetFontSize() * 5.5f)};
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (Available - Width * 3.0f - Gap * 2.0f) * 0.5f));

        for (Index_t Index{}; Index < std::size(Modes); ++Index) {
            if (Index != 0) {
                ImGui::SameLine(0.0f, Gap);
            }

            if (EditorStyle::Button(Labels[Index], {Width, 0.0f}, mMode == Modes[Index]) && mMode != Modes[Index]) {
                if (mMode == EMode::Sculpt) {
                    FinishStroke();
                    ClearBrush();
                }

                mMode = Modes[Index];
            }
        }
    }

    void FLandscapeWidget::DrawTargetPicker() {
        if (!BeginSettings("LandscapeTarget")) {
            return;
        }

        auto* Context{GetEditorContext()};
        const auto* World{Context->GetWorld()};
        const auto* Target{GetTarget()};

        BeginSetting("Landscape");
        ImGui::BeginDisabled(!Context->CanEditWorld());
        if (ImGui::BeginCombo("##LandscapeTarget", Target != nullptr ? Target->GetName().c_str() : "None")) {
            if (World != nullptr) {
                for (const auto* Level : World->GetActiveLevels()) {
                    if (Level == nullptr) {
                        continue;
                    }

                    for (const auto& Actor : Level->GetActors()) {
                        auto* Landscape{CoreUObject::Cast<Engine::ALandscape>(Actor.get())};
                        if (Landscape == nullptr || Landscape->IsPendingDestroy()) {
                            continue;
                        }

                        ImGui::PushID(Landscape);
                        const bool Selected{Landscape == Target};
                        if (ImGui::Selectable(Landscape->GetName().c_str(), Selected)) {
                            SetTarget(Landscape);
                            Context->SelectActor(CoreUObject::MakeObjectRef<Engine::AActor>(Landscape));
                        }
                        if (Selected) {
                            ImGui::SetItemDefaultFocus();
                        }

                        ImGui::PopID();
                    }
                }
            }

            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        ImGui::EndTable();
    }

    void FLandscapeWidget::DrawManage() {
        const Index_t Pressed{DrawPalette("ManageTools", ManageTools, mShowImportExport ? 1u : 0u)};
        if (Pressed < 2) {
            mShowImportExport = Pressed == 1;
        }

        ImGui::Spacing();
        if (mShowImportExport) {
            DrawImportExport();
            DrawEditLayers();
        } else {
            DrawNewLandscape();
            DrawTargetPicker();
        }
    }

    void FLandscapeWidget::DrawNewLandscape() {
        if (!DrawSection("New Landscape")) {
            return;
        }

        auto* Context{GetEditorContext()};
        ImGui::BeginDisabled(!Context->CanEditWorld());
        if (ImGui::RadioButton("Create New", !mCreateFromHeightmap)) {
            mCreateFromHeightmap = false;
            mError.clear();
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("From Heightmap", mCreateFromHeightmap)) {
            mCreateFromHeightmap = true;
            mError.clear();
        }

        if (BeginSettings("NewLandscapeSettings")) {
            if (mCreateFromHeightmap) {
                BeginSetting("Heightmap Asset");
                if (mAssetCatalog != nullptr && mThumbnails != nullptr) {
                    if (mAssetPicker.Draw(*mAssetCatalog, *mThumbnails, "Heightmap", mSettings.mHeightmapPath, Asset::EAssetType::Texture, {}, "None", "", false)) {
                        mError.clear();
                    }
                } else {
                    ImGui::BeginDisabled();
                    DrawFixedCombo("##Heightmap", "None");
                    ImGui::EndDisabled();
                }

                BeginSetting("Flip Y Axis");
                ImGui::Checkbox("##FlipHeightmapY", &mSettings.mFlipHeightmapY);
            }

            ImGui::BeginDisabled();
            BeginSetting("Material");
            DrawFixedCombo("##Material", "None");
            ImGui::EndDisabled();

            float Location[]{mSettings.mLocation.x, mSettings.mLocation.y, mSettings.mLocation.z};
            BeginSetting("Location (m)");
            if (ImGui::InputFloat3("##Location", Location)) {
                mSettings.mLocation = {Location[0], Location[1], Location[2]};
            }

            ImGui::BeginDisabled();
            float Rotation[3]{};
            BeginSetting("Rotation");
            ImGui::InputFloat3("##Rotation", Rotation, "%.0f");
            float Scale[]{1.0f, 1.0f, 1.0f};
            BeginSetting("Scale");
            ImGui::InputFloat3("##Scale", Scale, "%.0f");
            ImGui::EndDisabled();

            BeginSetting("Quads Per Section");
            ImGui::InputInt("##QuadsPerSection", &mSettings.mQuadsPerSection, 0);

            Int32 SectionLayout{mSettings.mSectionsPerComponent == Engine::ELandscapeSectionsPerComponent::Four ? 1 : 0};
            BeginSetting("Sections Per Component");
            if (ImGui::Combo("##SectionsPerComponent", &SectionLayout, "1 x 1\0" "2 x 2\0")) {
                mSettings.mSectionsPerComponent = SectionLayout == 0 ? Engine::ELandscapeSectionsPerComponent::One : Engine::ELandscapeSectionsPerComponent::Four;
            }

            Int32 ComponentCount[]{mSettings.mComponentCountX, mSettings.mComponentCountY};
            BeginSetting("Component Count (X / Y)");
            if (ImGui::InputInt2("##ComponentCount", ComponentCount)) {
                mSettings.mComponentCountX = ComponentCount[0];
                mSettings.mComponentCountY = ComponentCount[1];
            }

            const Uint64 QuadsPerComponent{static_cast<Uint64>(std::max(0, mSettings.mQuadsPerSection)) * (SectionLayout == 0 ? 1u : 2u)};
            const Uint64 CountX{static_cast<Uint64>(std::max(0, mSettings.mComponentCountX))};
            const Uint64 CountY{static_cast<Uint64>(std::max(0, mSettings.mComponentCountY))};
            BeginSetting("Overall Resolution");
            if (QuadsPerComponent > 0 && CountX > 0 && CountY > 0) {
                ImGui::Text("%llu x %llu", static_cast<unsigned long long>(QuadsPerComponent * CountX + 1), static_cast<unsigned long long>(QuadsPerComponent * CountY + 1));
            } else {
                ImGui::TextDisabled("Invalid");
            }
            BeginSetting("Total Components");
            ImGui::Text("%llu", static_cast<unsigned long long>(CountX * CountY));

            BeginSetting("Proxy Size In Components");
            ImGui::InputInt("##ProxySizeInComponents", &mSettings.mProxySizeInComponents, 0);

            Int32 CollisionTessellation{mSettings.mSetCollisionTessFlag ? 0 : 1};
            BeginSetting("Collision Tessellation");
            if (ImGui::Combo("##CollisionTessellation", &CollisionTessellation, "setTessFlag()\0" "clearTessFlag()\0")) {
                mSettings.mSetCollisionTessFlag = CollisionTessellation == 0;
            }

            ImGui::EndTable();
        }

        ImGui::BeginDisabled(mCreateFromHeightmap && mSettings.mHeightmapPath.empty());
        if (DrawPanelAction(mCreateFromHeightmap ? "Import & Create" : "Create")) {
            auto Settings{mSettings};
            if (!mCreateFromHeightmap) {
                Settings.mHeightmapPath.clear();
                Settings.mFlipHeightmapY = false;
            }

            if (Context->CreateLandscape(Settings, mError)) {
                SetTarget(ResolveLandscape(Context->GetSelectedActor()));
            }
        }

        ImGui::EndDisabled();
        ImGui::EndDisabled();

        if (!mError.empty()) {
            ImGui::TextWrapped("%s", mError.c_str());
        }
    }

    void FLandscapeWidget::DrawImportExport() {
        if (DrawSection("Import / Export")) {
            if (ImGui::RadioButton("Import", !mShowExport)) {
                mShowExport = false;
            }
            ImGui::SameLine();
            if (ImGui::RadioButton("Export", mShowExport)) {
                mShowExport = true;
            }

            ImGui::BeginDisabled();
            if (BeginSettings("ImportExportSettings")) {
                bool Enabled{};
                char Path[1]{};
                BeginSetting("Heightmap File");
                ImGui::Checkbox("##IncludeHeightmap", &Enabled);
                ImGui::SameLine();
                const float BrowseWidth{ImGui::GetFrameHeight()};
                ImGui::SetNextItemWidth(std::max(1.0f, ImGui::GetContentRegionAvail().x - BrowseWidth - ImGui::GetStyle().ItemSpacing.x));
                ImGui::InputTextWithHint("##HeightmapFile", "Select a heightmap", Path, sizeof(Path));
                ImGui::SameLine();
                ImGui::Button("...##Browse", {BrowseWidth, 0.0f});

                if (!mShowExport) {
                    BeginSetting("Import Type");
                    DrawFixedCombo("##ImportType", "Original");
                }
                BeginSetting("Flip Y Axis");
                ImGui::Checkbox("##FlipY", &Enabled);
                BeginSetting(mShowExport ? "Export Mode" : "Import Mode");
                DrawFixedCombo("##Mode", "Loaded Only");

                if (mShowExport) {
                    BeginSetting("Export Single File");
                    bool SingleFile{true};
                    ImGui::Checkbox("##SingleFile", &SingleFile);
                    BeginSetting("Export Selected Edit Layer");
                    ImGui::Checkbox("##SelectedEditLayer", &Enabled);
                } else {
                    BeginSetting("Import Resolution");
                    DrawFixedCombo("##Resolution", "(Invalid)");
                }

                BeginSetting("Layers");
                ImGui::TextUnformatted("None");
                ImGui::EndTable();
            }
            DrawPanelAction(mShowExport ? "Export##Apply" : "Import##Apply");
            ImGui::EndDisabled();
        }

        if (DrawSection("Tool Settings##ImportExport")) {
            DrawTargetPicker();
            ImGui::BeginDisabled();
            if (BeginSettings("GizmoSettings")) {
                if (!mShowExport) {
                    float Location[3]{};
                    BeginSetting("Gizmo Import Location");
                    ImGui::InputFloat3("##GizmoLocation", Location, "%.1f");
                }
                BeginSetting("Snap Gizmo to Landscape Grid");
                DrawFixedCombo("##SnapGizmo", "None");
                ImGui::EndTable();
            }
            ImGui::EndDisabled();
        }
    }

    void FLandscapeWidget::DrawSculpt() {
        DrawPalette("SculptTools", SculptTools, 0);
        ImGui::Spacing();
        DrawTargetPicker();

        const bool HasTarget{GetTarget() != nullptr};
        const bool Editable{GetEditorContext()->CanEditWorld() && HasTarget && mSceneEditToken == 0};
        if (DrawSection("Tool Settings") && BeginSettings("SculptSettings")) {
            ImGui::BeginDisabled(!Editable);
            DrawFloatSetting("Tool Strength", "##Strength", mStrength, 0.1f, 64.0f, "%.1f m/s");
            ImGui::EndDisabled();
            ImGui::EndTable();
        }
        DrawBrushSettings(true, Editable);

        ImGui::TextWrapped("%s", HasTarget ? "LMB raises the terrain. Shift + LMB lowers it." : "Choose a Landscape to sculpt.");
        DrawEditLayers();
    }

    void FLandscapeWidget::DrawPaint() {
        DrawPalette("PaintTools", PaintTools, std::size(PaintTools));
        ImGui::Spacing();
        DrawTargetPicker();

        if (DrawSection("Tool Settings")) {
            ImGui::BeginDisabled();
            if (BeginSettings("PaintSettings")) {
                float Strength{0.3f};
                bool UseTargetValue{};
                DrawFloatSetting("Tool Strength", "##Strength", Strength, 0.0f, 1.0f, "%.2f");
                BeginSetting("Use Target Value");
                ImGui::Checkbox("##UseTargetValue", &UseTargetValue);
                BeginSetting("Painting Restriction");
                DrawFixedCombo("##PaintingRestriction", "None");
                ImGui::EndTable();
            }
            ImGui::EndDisabled();
        }

        DrawBrushSettings(false, false);
        DrawEditLayers();

        if (DrawSection("Target Layers") && BeginSettings("TargetLayers")) {
            ImGui::BeginDisabled();
            BeginSetting("Layers");
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("No paint layers");
            ImGui::SameLine();
            EditorStyle::IconButton("Add Target Layer", EEditorIcon::Add);
            ImGui::EndDisabled();
            ImGui::EndTable();
        }
    }

    void FLandscapeWidget::DrawBrushSettings(bool Sculpt, bool Editable) {
        if (!DrawSection("Brush Settings") || !BeginSettings("BrushSettings")) {
            return;
        }

        ImGui::BeginDisabled();
        BeginSetting("Brush Type");
        DrawFixedCombo("##BrushType", "Circle");
        BeginSetting("Falloff Type");
        DrawFixedCombo("##FalloffType", "Smooth");
        ImGui::EndDisabled();

        float PaintRadius{12.0f};
        float PaintFalloff{0.6f};
        ImGui::BeginDisabled(!Editable);
        DrawFloatSetting("Brush Size (Radius)", "##Radius", Sculpt ? mRadius : PaintRadius, 1.0f, 128.0f, "%.1f m");
        DrawFloatSetting("Brush Falloff", "##Falloff", Sculpt ? mFalloff : PaintFalloff, 0.0f, 1.0f, "%.2f");
        ImGui::EndDisabled();
        ImGui::EndTable();
    }

    void FLandscapeWidget::DrawEditLayers() {
        if (DrawSection("Edit Layers") && BeginSettings("EditLayers")) {
            ImGui::BeginDisabled();
            BeginSetting("Layers");
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("No edit layers");
            ImGui::SameLine();
            EditorStyle::IconButton("Add Edit Layer", EEditorIcon::Add);
            ImGui::EndDisabled();
            ImGui::EndTable();
        }

        if (DrawSection("Edit Layer Blueprint Brushes") && BeginSettings("BlueprintBrushes")) {
            ImGui::BeginDisabled();
            BeginSetting("Brushes");
            DrawFixedCombo("##BlueprintBrush", "None");
            ImGui::EndDisabled();
            ImGui::EndTable();
        }
    }

    Engine::ALandscape* FLandscapeWidget::GetTarget() const {
        auto* World{GetEditorContext()->GetWorld()};
        if (auto* Target{mTarget.Get()}; Target != nullptr && Target->GetWorld() == World && !Target->IsPendingDestroy()) {
            return Target;
        }

        auto* Target{World != nullptr && mTargetGuid.IsValid() ? CoreUObject::Cast<Engine::ALandscape>(World->FindObjectByGuid(mTargetGuid)) : nullptr};
        mTarget = CoreUObject::MakeObjectRef(Target);

        return Target;
    }

    void FLandscapeWidget::SetTarget(Engine::ALandscape* Target) {
        FinishStroke();
        ClearBrush();
        mTargetGuid = Target != nullptr ? Target->GetGuid() : Core::FGuid::Null();
        mTarget = CoreUObject::MakeObjectRef(Target);
    }

    void FLandscapeWidget::FinishStroke() {
        if (mSceneEditToken != 0) {
            if (auto* Landscape{mStrokeTarget.Get()}; Landscape != nullptr && Landscape->GetWorld() == GetEditorContext()->GetWorld() && !Landscape->IsPendingDestroy()) {
                Landscape->FinishSculptHeight();
            }
            GetEditorContext()->EndSceneEdit(mSceneEditToken);
        }

        mSceneEditToken = 0;
        mStrokeTarget = {};
        mStrokeViewport = nullptr;
        mHasLastGrid = false;
    }

    void FLandscapeWidget::ClearBrush() {
        mBrushTile = {};
        mBrushViewport = nullptr;
    }

    bool FLandscapeWidget::GetBrushPoint(const Engine::ALandscape& Landscape, Uint32 Quads, const FVector2& Grid, FVector& Point) const {
        if (Grid.x < 0.0f || Grid.y < 0.0f) {
            return false;
        }

        const auto* World{Landscape.GetWorld()};
        const auto* Subsystem{World != nullptr ? World->GetSubsystem<Engine::ULandscapeSubsystem>() : nullptr};
        const auto* Info{Subsystem != nullptr ? Subsystem->FindLandscapeInfo(Landscape) : nullptr};
        const float TileSize{static_cast<float>(Quads)};
        const Int32 TileX{static_cast<Int32>(Grid.x / TileSize)};
        const Int32 TileY{static_cast<Int32>(Grid.y / TileSize)};
        const auto* Tile{Info != nullptr ? Info->FindLandscapeComponent(TileX, TileY).Get() : nullptr};
        if (Tile == nullptr || Tile->GetHeightmapRegion().mSamplesPerSide != Quads + 1) {
            return false;
        }

        const auto& Region{Tile->GetHeightmapRegion()};
        const auto* Texture{Region.mTexture.Get()};
        if (Texture == nullptr) {
            return false;
        }

        const float X{std::clamp(Grid.x - TileX * TileSize, 0.0f, TileSize)};
        const float Y{std::clamp(Grid.y - TileY * TileSize, 0.0f, TileSize)};
        const Uint32 Left{static_cast<Uint32>(X)};
        const Uint32 Top{static_cast<Uint32>(Y)};
        const Uint32 Right{std::min(Quads, Left + 1)};
        const Uint32 Bottom{std::min(Quads, Top + 1)};
        const float UpperHeight{std::lerp(Region.ReadHeight(*Texture, Left, Top), Region.ReadHeight(*Texture, Right, Top), X - Left)};
        const float LowerHeight{std::lerp(Region.ReadHeight(*Texture, Left, Bottom), Region.ReadHeight(*Texture, Right, Bottom), X - Left)};
        const float Height{std::lerp(UpperHeight, LowerHeight, Y - Top)};
        constexpr float QuadSize{Engine::LandscapeQuadSize.GetBase()};
        Point = Tile->GetWorldMatrix().TransformPosition({X * QuadSize, Y * QuadSize, Height + 0.06f});

        return true;
    }

    Engine::ALandscape* FLandscapeWidget::ResolveLandscape(Engine::AActor* Actor) {
        const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(Actor)};

        return Proxy != nullptr ? Proxy->GetLandscapeActor().Get() : CoreUObject::Cast<Engine::ALandscape>(Actor);
    }
}
