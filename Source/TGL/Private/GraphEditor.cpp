/**
 * @file
 * @brief 그래프 뷰를 공용 캔버스에 표시하고 편집 제스처를 도메인 요청으로 전달합니다.
 * @ingroup TGL
 */

#include "TGL/GraphEditor.h"
#include "TGL/NodeBuilder.h"

#include <imgui_internal.h>
#include <cctype>
#include <cstdio>

using namespace TGL;

/** @brief 그래프 편집기에서 사용하는 내부 표시 및 입력 처리 함수입니다. */
namespace {

    /**
     * @brief 현재 프레임에 그릴 핀의 레이블, 색상 및 연결 상태입니다.
     */
    struct FPinPresentation {
        FEndpoint mEndpoint{}; ///< 핀에 대응하는 문서 끝점입니다.
        const char* mLabel{}; ///< 핀의 표시 이름입니다.
        ImVec4 mColor{}; ///< 핀 아이콘 색입니다.
        bool mConnected{}; ///< 현재 뷰에서 사용 중인 핀인지 나타냅니다.
        std::optional<std::string> mDefaultValue{};
    };

    /**
     * @brief 압축 색상이나 공용 기본 색상에서 표시용 색을 구합니다.
     * @param Color 압축된 색이며 0이면 기본값을 사용합니다.
     * @return RGBA 색입니다.
     */
    ImVec4 PinColor(ImU32 Color) {
        return Color != 0 ? ImGui::ColorConvertU32ToFloat4(Color) : Canvas::ConnectionColor(Canvas::EConnectionRole::Default);
    }

    /**
     * @brief 팔레트 표시 문자열에 검색어가 있는지 비교합니다.
     * @param Text 검색 대상 문자열입니다.
     * @param Search 찾을 문자열입니다.
     * @return 검색어가 비었거나 대상에 포함되면 true입니다.
     */
    bool Matches(std::string_view Text, std::string_view Search) {
        const auto Equal{[](unsigned char Left, unsigned char Right) {
            return std::tolower(Left) == std::tolower(Right);
        }};

        return Search.empty() || std::search(Text.begin(), Text.end(), Search.begin(), Search.end(), Equal) != Text.end();
    }

    bool SelectOption(const FPropertyView& Property, std::string& Choice) {
        for (const std::string& Option : Property.mOptions) {
            if (ImGui::Selectable(Option.empty() ? "(값)" : Option.c_str(), Option == Choice) && Option != Choice) {
                Choice = Option;
                return true;
            }
        }

        return false;
    }

    bool EditNodeChoice(const FPropertyView& Property, std::string& Choice) {
        const ImGuiStyle& Style{ImGui::GetStyle()};
        const float Height{ImGui::GetFrameHeight()};
        const bool Pressed{ImGui::InvisibleButton("##Value", {ImGui::CalcItemWidth(), Height}, ImGuiButtonFlags_EnableNav)};
        const ImVec2 Min{ImGui::GetItemRectMin()};
        const ImVec2 Max{ImGui::GetItemRectMax()};
        const ImU32 Fill{ImGui::GetColorU32(ImGui::IsItemActive() ? ImGuiCol_FrameBgActive : ImGui::IsItemHovered() ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg)};
        ImGui::RenderFrame(Min, Max, Fill, true, Style.FrameRounding);
        ImGui::RenderTextClipped({Min.x + Style.FramePadding.x, Min.y + Style.FramePadding.y}, {Max.x - Height, Max.y}, Choice.c_str(), nullptr, nullptr);
        ImGui::RenderArrow(ImGui::GetWindowDrawList(), {Max.x - Height + Style.FramePadding.y, Min.y + Style.FramePadding.y}, ImGui::GetColorU32(ImGuiCol_Text), ImGuiDir_Down);

        const ImGuiID PopupId{ImGui::GetID("##NodeOptions")};
        if (!Pressed && !ImGui::IsPopupOpen(PopupId, ImGuiPopupFlags_None)) {
            return false;
        }

        const ImRect Anchor{Canvas::ToScreen(Min), Canvas::ToScreen(Max)};
        Canvas::Suspend();
        if (Pressed) {
            ImGui::OpenPopupEx(PopupId);
        }

        bool Changed{};
        if (ImGui::BeginComboPopup(PopupId, Anchor, ImGuiComboFlags_HeightRegular)) {
            Changed = SelectOption(Property, Choice);
            ImGui::EndCombo();
        }

        Canvas::Resume();
        return Changed;
    }

    /**
     * @brief 속성 타입에 맞는 공용 ImGui 입력을 표시합니다.
     * @param Property 속성의 표시 정보와 편집 설정입니다.
     * @param[in,out] Value 입력에 의해 바뀌는 값의 복사본입니다.
     * @return 입력으로 값이 바뀌었으면 true입니다.
     */
    bool EditProperty(const FPropertyView& Property, FPropertyValue& Value, bool InNode = false) {
        if (!Property.mOptions.empty()) {
            auto* Choice{std::get_if<std::string>(&Value)};
            if (Choice == nullptr) {
                return false;
            }

            if (InNode) {
                return EditNodeChoice(Property, *Choice);
            }

            if (!ImGui::BeginCombo("##Value", Choice->empty() ? "(값)" : Choice->c_str())) {
                return false;
            }

            const bool Changed{SelectOption(Property, *Choice)};
            ImGui::EndCombo();

            return Changed;
        }

        if (auto* Bool{std::get_if<bool>(&Value)}) {
            return ImGui::Checkbox("##Value", Bool);
        }

        if (auto* Integer{std::get_if<std::int64_t>(&Value)}) {
            return ImGui::InputScalar("##Value", ImGuiDataType_S64, Integer);
        }

        if (auto* Real{std::get_if<double>(&Value)}) {
            if (Property.mNumeric) {
                const FNumericEditor& Numeric{*Property.mNumeric};

                if (Numeric.mSlider) {
                    return ImGui::SliderScalar("##Value", ImGuiDataType_Double, Real, &Numeric.mMin, &Numeric.mMax, "%.3f", ImGuiSliderFlags_AlwaysClamp);
                }

                const bool Bounded{Numeric.mMin < Numeric.mMax};

                return ImGui::DragScalar("##Value", ImGuiDataType_Double, Real, Numeric.mStep, Bounded ? &Numeric.mMin : nullptr, Bounded ? &Numeric.mMax : nullptr, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            }

            return ImGui::InputDouble("##Value", Real);
        }

        std::string& Text{std::get<std::string>(Value)};
        std::vector<char> Buffer{};
        Buffer.resize(Text.size() + 256);
        std::ranges::copy(Text, Buffer.begin());

        if (!ImGui::InputText("##Value", Buffer.data(), Buffer.size())) {
            return false;
        }

        Text = Buffer.data();

        return true;
    }

    /**
     * @brief 속성값을 노드나 핀에서 읽을 수 있는 문자열로 만듭니다.
     * @param Value 표시할 속성값입니다.
     * @return 값의 표시 문자열입니다.
     */
    std::string DisplayValue(const FPropertyValue& Value) {
        if (const auto* Bool{std::get_if<bool>(&Value)}) {
            return *Bool ? "True" : "False";
        }

        if (const auto* Integer{std::get_if<std::int64_t>(&Value)}) {
            return std::to_string(*Integer);
        }

        if (const auto* Real{std::get_if<double>(&Value)}) {
            char Text[32]{};

            std::snprintf(Text, sizeof(Text), "%.4g", *Real);

            return Text;
        }

        return std::get<std::string>(Value);
    }

}

void FNodePalette::Reset() {
    mSearch.fill('\0');
    mFocus = true;
}

std::optional<std::size_t> FNodePalette::Draw(std::span<const FNodeAction> Actions) {
    if (mFocus) {
        ImGui::SetKeyboardFocusHere();
        mFocus = false;
    }

    ImGui::SetNextItemWidth(std::max(220.0f, ImGui::GetContentRegionAvail().x));
    ImGui::InputTextWithHint("##Search", "Search nodes", mSearch.data(), mSearch.size());

    const std::string_view Search{mSearch.data()};

    for (std::size_t Index{}; Index < Actions.size(); ++Index) {
        const FNodeAction& Action{Actions[Index]};

        if (Matches(Action.mName, Search) || Matches(Action.mCategory, Search)) {
            const std::string Label{Action.mCategory.empty() ? Action.mName : Action.mCategory + " / " + Action.mName};

            ImGui::PushID(Action.mKey.c_str());
            const bool Picked{ImGui::Selectable(Label.c_str())};
            ImGui::PopID();

            if (Picked) {
                return Index;
            }
        }
    }

    return std::nullopt;
}

FGraphEditor::FGraphEditor(Canvas::EPinHoverStyle PinHoverStyle)
    : mContext{Canvas::CreateEditor()},
      mPinHoverStyle{PinHoverStyle} {
}

FGraphEditor::~FGraphEditor() {
    Canvas::DestroyEditor(mContext);
}

FGraphEvents FGraphEditor::Draw(const char* Id, const IGraphDocument& Document, const IGraphSchema& Schema, IGraphEditTarget* Target, ImVec2 Size, const FGraphOverlay& Overlay, bool EditTopology, const FNodePreviewResolver& ResolvePreview) {
    if (mDocument != &Document) {
        if (mDocument != nullptr) {
            mPins.clear();
            mEndpoints.clear();
            mNextPin = 1;
            mSelection.clear();
            mPendingSelection.reset();
            mAdvancedOpen.clear();
            Canvas::DestroyEditor(mContext);
            mContext = Canvas::CreateEditor();
        }

        mDocument = &Document;
        Fit();
    }

    Canvas::EditorContext* Previous{Canvas::GetCurrentEditor()};
    Canvas::SetCurrentEditor(mContext);
    Canvas::GetStyle().mPinHoverStyle = mPinHoverStyle;
    const FGraphView View{Document.ReadView()};
    mDiagnostics = Schema.ValidateDocument(View);
    FGraphEvents Result{};

    const bool CanEditTopology{Target != nullptr && EditTopology};

    if (!Canvas::Begin(Id, Size, !CanEditTopology)) {
        Canvas::SetCurrentEditor(Previous);

        return Result;
    }

    Result.mVisible = true;
    std::optional<FEdit> Edit{};

    std::set<FPinKey> Connected{};

    for (const FLinkView& Link : View.mLinks) {
        Connected.emplace(Link.mFrom, EPinDirection::Output);
        Connected.emplace(Link.mTo, EPinDirection::Input);

        if (Link.mArrow) {
            Canvas::DeclareTransition(Link.mId, GetPin(Link.mFrom, EPinDirection::Output), GetPin(Link.mTo, EPinDirection::Input), GetNodeId(Link.mFrom) == GetNodeId(Link.mTo));
        }
    }

    for (const FNodeView& Node : View.mNodes) {
        if (mResetLayout) {
            Canvas::SetNodePosition(Node.mId, {Node.mPosition.mX, Node.mPosition.mY});
        }

        Canvas::SyncNodePosition(Node.mId, {Node.mPosition.mX, Node.mPosition.mY});
        DrawNode(Connected, Node, Overlay, Target != nullptr ? &Edit : nullptr, ResolvePreview ? ResolvePreview(Node) : std::nullopt);
    }

    mResetLayout = false;

    for (const FLinkView& Link : View.mLinks) {
        Canvas::Link(Link.mId, GetPin(Link.mFrom, EPinDirection::Output), GetPin(Link.mTo, EPinDirection::Input), PinColor(Link.mColor), Link.mWidth > 0.0f ? Link.mWidth : Canvas::LinkWidth, Link.mLabel);

        if (std::ranges::find(Overlay.mActiveLinks, Link.mId) != Overlay.mActiveLinks.end()) {
            Canvas::Flow(Link.mId);
        }
    }

    if (mPendingSelection) {
        Canvas::ClearSelection();

        for (const FSelectionItem& Item : *mPendingSelection) {
            if (const auto* Node{std::get_if<FNodeId>(&Item)}) {
                Canvas::SelectNode(*Node, true);
            } else {
                Canvas::SelectLink(std::get<FLinkId>(Item), true);
            }
        }

        mPendingSelection.reset();
    }

    if (CanEditTopology) {
        if (auto TopologyEdit{DrawEditControls(View, Schema)}) {
            Edit = std::move(TopologyEdit);
        }
    }

    if (const FLinkView* Hovered{FindLink(View, Canvas::GetHoveredLink())}; Hovered != nullptr && !Hovered->mTooltip.empty()) {
        Canvas::Suspend();
        ImGui::SetTooltip("%s", Hovered->mTooltip.c_str());
        Canvas::Resume();
    }

    Result.mBackgroundClicked = Canvas::IsBackgroundClicked();

    if (const FNodeId Node{Canvas::GetDoubleClickedNode()}) {
        Result.mActivated = Node;
    } else if (const FLinkId Link{Canvas::GetDoubleClickedLink()}) {
        Result.mActivated = Link;
    }

    const ImVec2 Pointer{Canvas::GetPointerPosition()};
    Result.mPointerPosition = {Pointer.x, Pointer.y};
    FNodeId ContextNode{};
    FLinkId ContextLink{};

    if (CanEditTopology && Canvas::ShowNodeContextMenu(&ContextNode)) {
        Canvas::SelectNode(ContextNode);
        Result.mContextItem = ContextNode;
    } else if (CanEditTopology && Canvas::ShowLinkContextMenu(&ContextLink)) {
        Canvas::SelectLink(ContextLink);
        Result.mContextItem = ContextLink;
    }

    Canvas::End();
    const auto Selection{Canvas::GetSelection()};

    if (!std::ranges::equal(Selection, mSelection)) {
        mSelection.assign(Selection.begin(), Selection.end());
        Result.mSelectionChanged = true;
    }

    const auto Moves{Canvas::GetMovedNodes()};

    if (!Edit && CanEditTopology && !Moves.empty()) {
        Edit = FMoveNodes{{Moves.begin(), Moves.end()}};
    }

    if (Edit) {
        Result.mEdit = SubmitEdit(*Target, *Edit);
    }

    if (!Moves.empty() && (!Result.mEdit || Result.mEdit->mStatus != EEditStatus::Applied || !std::holds_alternative<FMoveNodes>(*Edit))) {
        const FGraphView CurrentView{Document.ReadView()};

        for (const FMoveNode& Move : Moves) {
            if (const FNodeView* Node{FindNode(CurrentView, Move.mNode)}) {
                Canvas::SetNodePosition(Node->mId, {Node->mPosition.mX, Node->mPosition.mY});
            }
        }
    }

    Canvas::SetCurrentEditor(Previous);

    return Result;
}

FEditResult FGraphEditor::DrawDetails(const IGraphDocument& Document, IGraphEditTarget* Target, const FPropertyEditor& CustomEditor) {
    if (mDocument != &Document || mSelection.size() != 1) {
        return {};
    }

    const FGraphView View{Document.ReadView()};
    const FSelectionItem& Item{mSelection.front()};
    std::span<const FPropertyView> Properties{};

    if (const auto* Id{std::get_if<FNodeId>(&Item)}) {
        if (const FNodeView* Node{FindNode(View, *Id)}) {
            Properties = Node->mProperties;
        }
    } else if (const FLinkView* Link{FindLink(View, std::get<FLinkId>(Item))}) {
        Properties = Link->mProperties;
    }

    for (const FDiagnostic& Diagnostic : mDiagnostics) {
        if (Diagnostic.mItem == Item) {
            ImGui::TextColored({1.0f, 0.57f, 0.4f, 1.0f}, "%s", Diagnostic.mMessage.c_str());
        }
    }

    std::optional<FSetProperty> Change{};
    ImGui::PushID(std::holds_alternative<FNodeId>(Item) ? "NodeDetails" : "LinkDetails");
    ImGui::PushID(std::visit([](const auto& Id) { return reinterpret_cast<const void*>(Id.Get()); }, Item));

    for (const FPropertyView& Property : Properties) {
        ImGui::PushID(Property.mKey.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(Property.mName.c_str());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::BeginDisabled(Target == nullptr || Property.mReadOnly);

        FPropertyValue Value{Property.mValue};

        const bool Changed{!Property.mCustomEditor.empty() && CustomEditor ? CustomEditor(Property, Value) : EditProperty(Property, Value)};

        if (Target != nullptr && !Property.mReadOnly && Changed) {
            Change = FSetProperty{Item, Property.mKey, std::move(Value)};
        }

        ImGui::EndDisabled();
        ImGui::PopID();
    }

    ImGui::PopID();
    ImGui::PopID();

    return Change ? SubmitEdit(*Target, *Change) : FEditResult{};
}

FEditResult FGraphEditor::SubmitEdit(IGraphEditTarget& Target, const FEdit& Edit) {
    FEditResult Result{Target.Apply(Edit)};

    if (Result.mStatus == EEditStatus::Applied && Result.mCreatedNode) {
        const FSelectionItem Created[]{Result.mCreatedNode};
        SetSelection(Created);
    }

    return Result;
}

void FGraphEditor::Fit() {
    Canvas::EditorContext* Previous{Canvas::GetCurrentEditor()};

    Canvas::SetCurrentEditor(mContext);
    Canvas::NavigateToContent();
    Canvas::SetCurrentEditor(Previous);
}

void FGraphEditor::ResetLayout() {
    mResetLayout = true;
    Fit();
}

std::span<const FSelectionItem> FGraphEditor::GetSelection() const {
    return mSelection;
}

void FGraphEditor::SetSelection(std::span<const FSelectionItem> Selection) {
    std::vector<FSelectionItem> Items{Selection.begin(), Selection.end()};
    mSelection = Items;
    mPendingSelection = std::move(Items);
}

FPinId FGraphEditor::GetPin(const FEndpoint& Endpoint, EPinDirection Direction) {
    const auto [Found, Inserted]{mPins.try_emplace(FPinKey{Endpoint, Direction}, FPinId{mNextPin})};

    if (Inserted) {
        mEndpoints.emplace(mNextPin++, Found->first);
    }

    return Found->second;
}

void FGraphEditor::DrawNode(const std::set<FPinKey>& ConnectedPins, const FNodeView& Node, const FGraphOverlay& Overlay, std::optional<FEdit>* InlineEdit, const std::optional<FNodePreview>& Preview) {
    const auto IsConnected{[&ConnectedPins](const FEndpoint& Endpoint, EPinDirection Direction) {
        return ConnectedPins.contains(FPinKey{Endpoint, Direction});
    }};
    std::vector<FPinPresentation> Inputs{};
    std::vector<FPinPresentation> Outputs{};

    for (const FPinView& Pin : Node.mPins) {
        const FEndpoint Endpoint{FPinRef{Node.mId, Pin.mId}};
        const bool Input{Pin.mDirection == EPinDirection::Input};
        const bool Connected{IsConnected(Endpoint, Pin.mDirection)};
        FPinPresentation Presentation{ Endpoint, Pin.mName.c_str(), PinColor(Pin.mColor), Connected };

        if (Input && !Connected && Pin.mDefaultValue) {
            Presentation.mDefaultValue = DisplayValue(*Pin.mDefaultValue);
        }

        (Input ? Inputs : Outputs).push_back(std::move(Presentation));
    }

    const ImVec4 TransitionColor{Canvas::ConnectionColor(Canvas::EConnectionRole::Transition)};

    if (Node.mTransitionInput) {
        Inputs.push_back({Node.mId, "In", TransitionColor, IsConnected(Node.mId, EPinDirection::Input)});
    }

    if (Node.mTransitionOutput) {
        Outputs.push_back({Node.mId, "Out", TransitionColor, IsConnected(Node.mId, EPinDirection::Output)});
    }

    FNodeBuilder Builder{};
    const bool HasOptions{std::ranges::any_of(Node.mProperties, [](const FPropertyView& Property) {
        return Property.mShowInNode && Property.mAdvanced;
    })};
    bool* AdvancedOpen{HasOptions ? &mAdvancedOpen[Node.mId.Get()] : nullptr};
    const bool Expanded{AdvancedOpen != nullptr && *AdvancedOpen};
    const auto ShowProperty{[Expanded](const FPropertyView& Property) {
        return Property.mShowInNode && (!Property.mAdvanced || Expanded);
    }};
    const bool HasProperties{std::ranges::any_of(Node.mProperties, ShowProperty)};
    const bool PreviewOnInputSide{Preview && (Outputs.empty() || Inputs.size() < Outputs.size())};
    const bool PreviewOnOutputSide{Preview && !Outputs.empty() && Inputs.size() > Outputs.size()};
    const bool SidePreview{PreviewOnInputSide || PreviewOnOutputSide};
    constexpr float PreviewSize{112.0f};
    Builder.FitHeader(Node.mTitle.c_str(), Node.mType.c_str());
    const std::size_t Rows{std::max(Inputs.size(), Outputs.size())};

    for (std::size_t Row{}; Row < Rows; ++Row) {
        const FPinPresentation* Input{ Row < Inputs.size() ? &Inputs[Row] : nullptr };
        const char* Output{ Row < Outputs.size() ? Outputs[Row].mLabel : nullptr };
        const char* DefaultValue{ Input != nullptr && Input->mDefaultValue ? Input->mDefaultValue->c_str() : nullptr };
        Builder.FitPins(Input != nullptr ? Input->mLabel : nullptr, Output, DefaultValue);
    }

    std::vector<std::string> Values{};
    Values.reserve(Node.mProperties.size());

    for (const FPropertyView& Property : Node.mProperties) {
        const std::string& Value{Values.emplace_back(Property.mDisplayValue.value_or(DisplayValue(Property.mValue)))};

        if (ShowProperty(Property)) {
            if (!Property.mInlineEditable || Property.mOptions.empty()) {
                Builder.FitProperty(Property.mName.c_str(), Property.mInlineEditable ? "000.0000      " : Value.c_str());
            } else {
                for (const std::string& Option : Property.mOptions) {
                    Builder.FitProperty(Property.mName.c_str(), Option.c_str(), ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.x * 2.0f);
                }
            }
        }
    }

    if (SidePreview) {
        Builder.FitColumns(PreviewOnInputSide ? PreviewSize : 0.0f, PreviewOnOutputSide ? PreviewSize : 0.0f);
    }

    if (!Node.mSummary.empty()) {
        Builder.FitText(Node.mSummary.c_str());
    }

    std::vector<const std::string*> Messages{};

    for (const FDiagnostic& Diagnostic : mDiagnostics) {
        if (Diagnostic.mItem == FSelectionItem{Node.mId}) {
            Messages.push_back(&Diagnostic.mMessage);
            Builder.FitText(Diagnostic.mMessage.c_str());
        }
    }

    const Canvas::Style& Style{Canvas::GetStyle()};
    const bool Active{std::ranges::find(Overlay.mActiveNodes, Node.mId) != Overlay.mActiveNodes.end()};

    const bool Highlight{Node.mBorderColor != 0 || Active};

    if (Highlight) {
        Canvas::PushStyleColor(Canvas::NodeBorder, Node.mBorderColor != 0 ? PinColor(Node.mBorderColor) : Style.mActiveColor);
        Canvas::PushNodeBorderWidth(1.75f);
    }

    const ImVec4 Accent{ImGui::ColorConvertU32ToFloat4(Node.mColor)};
    Builder.Begin(Node.mId, 136.0f, Node.mMovable);
    Builder.Header(Node.mTitle.c_str(), Node.mType.c_str(), Node.mColor != 0 ? &Accent : nullptr);

    if (SidePreview) {
        ImGui::BeginGroup();
    }

    const std::size_t PinRows{SidePreview ? Inputs.size() : Rows};
    for (std::size_t Row{}; Row < PinRows; ++Row) {
        if (Row < Inputs.size()) {
            const FPinPresentation& Pin{Inputs[Row]};
            const char* DefaultValue{ Pin.mDefaultValue ? Pin.mDefaultValue->c_str() : nullptr };
            Builder.InputPin(GetPin(Pin.mEndpoint, EPinDirection::Input), Pin.mLabel, Pin.mConnected, Pin.mColor, DefaultValue, std::holds_alternative<FNodeId>(Pin.mEndpoint));
        }

        if (!SidePreview && Row < Outputs.size()) {
            const FPinPresentation& Pin{Outputs[Row]};
            Builder.OutputPin(GetPin(Pin.mEndpoint, EPinDirection::Output), Pin.mLabel, Pin.mConnected, Pin.mColor, Row < Inputs.size(), std::holds_alternative<FNodeId>(Pin.mEndpoint));
        }
    }

    const bool HasDetails{!Node.mSummary.empty() || !Messages.empty() || Node.mProgress};
    if (!SidePreview && (Preview || HasProperties || HasDetails)) {
        Builder.BeginBody();
    }

    if (HasProperties) {
        for (std::size_t Index{}; Index < Values.size(); ++Index) {
            const FPropertyView& Property{Node.mProperties[Index]};

            if (!ShowProperty(Property)) {
                continue;
            }

            if (InlineEdit != nullptr && Property.mInlineEditable && !Property.mReadOnly) {
                FPropertyValue Value{Property.mValue};
                ImGui::PushID(Property.mKey.c_str());
                Builder.BeginPropertyInput(Property.mName.c_str());
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
                ImGui::PushStyleColor(ImGuiCol_FrameBg, Style.mNodeFieldBackground);
                ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(31, 42, 55, 255));
                ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(40, 54, 69, 255));
                ImGui::PushStyleColor(ImGuiCol_Border, Style.mNodeFieldBorder);

                if (EditProperty(Property, Value, true)) {
                    *InlineEdit = FSetProperty{Node.mId, Property.mKey, std::move(Value)};
                }

                ImGui::PopStyleColor(4);
                ImGui::PopStyleVar(2);
                ImGui::PopID();
            } else {
                Builder.DrawProperty(Property.mName.c_str(), Values[Index].c_str());
            }
        }
    }

    if (Preview && !PreviewOnOutputSide) {
        Builder.DrawPreview(Preview->mTexture, Preview->mPlaceholder, PreviewSize, false);
    }

    if (SidePreview) {
        ImGui::EndGroup();
        if (!Outputs.empty()) {
            ImGui::SameLine(0.0f, 0.0f);
            ImGui::BeginGroup();

            for (const FPinPresentation& Pin : Outputs) {
                Builder.OutputPin(GetPin(Pin.mEndpoint, EPinDirection::Output), Pin.mLabel, Pin.mConnected, Pin.mColor, false, std::holds_alternative<FNodeId>(Pin.mEndpoint));
            }

            if (PreviewOnOutputSide) {
                Builder.DrawPreview(Preview->mTexture, Preview->mPlaceholder, PreviewSize, true);
            }

            ImGui::EndGroup();
        }

        if (HasDetails) {
            Builder.BeginBody();
        }
    }

    if (!Node.mSummary.empty()) {
        Builder.DrawText(Node.mSummary.c_str(), ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    }

    if (Node.mProgress) {
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, Style.mActiveColor);
        ImGui::ProgressBar(*Node.mProgress, {Builder.GetWidth(), 4.0f}, "");
        ImGui::PopStyleColor();
    }

    for (const std::string* Message : Messages) {
        Builder.DrawText(Message->c_str(), Style.mErrorColor);
    }

    if (AdvancedOpen != nullptr) {
        Builder.DrawAdvancedOptions(*AdvancedOpen);
    }

    Builder.End();

    if (Highlight) {
        Canvas::PopNodeBorderWidth();
        Canvas::PopStyleColor();
    }
}

void FGraphEditor::OpenPalette(ImVec2 Position, std::optional<FPinKey> Source) {
    mPalettePosition = {Position.x, Position.y};
    mPaletteSource = std::move(Source);
    mPalette.Reset();
    ImGui::OpenPopup("TGLNodePalette");
}

std::optional<FEdit> FGraphEditor::DrawEditControls(const FGraphView& View, const IGraphSchema& Schema) {
    std::optional<FEdit> Edit{};
    std::optional<FPinKey> SpawnFrom{};
    std::string Hint{};
    const ImVec2 Mouse{Canvas::GetPointerPosition()};

    if (Canvas::BeginCreate()) {
        FPinId From{};
        FPinId To{};

        if (Canvas::QueryNewLink(&From, &To) && From && To) {
            const FPinKey& Start{mEndpoints.at(From.Get())};
            const FPinKey& End{mEndpoints.at(To.Get())};
            const FConnect Connection{Start.second == EPinDirection::Output ? FConnect{Start.first, End.first} : FConnect{End.first, Start.first}};
            const FConnectionResult Verdict{Start.second == End.second ? FConnectionResult{EConnection::Reject, "Connect an output to an input."} : Schema.QueryConnection(View, Connection)};
            Hint = Verdict.mMessage;

            if (Verdict.mDecision == EConnection::Reject) {
                Canvas::RejectNewItem(Canvas::GetStyle().mErrorColor);
            } else if (Canvas::AcceptNewItem(Canvas::ConnectionColor(Canvas::EConnectionRole::Default))) {
                Edit = Connection;
            }
        } else if (Canvas::QueryNewNode(&From) && Canvas::AcceptNewItem(Canvas::ConnectionColor(Canvas::EConnectionRole::Default))) {
            SpawnFrom = mEndpoints.at(From.Get());
        }
    }

    Canvas::EndCreate();
    Canvas::Suspend();

    if (!Hint.empty()) {
        ImGui::SetTooltip("%s", Hint.c_str());
    }

    if (SpawnFrom || Canvas::ShowBackgroundContextMenu()) {
        OpenPalette(Mouse, std::move(SpawnFrom));
    }

    if (ImGui::BeginPopup("TGLNodePalette")) {
        const std::optional<FEndpoint> Source{mPaletteSource ? std::optional<FEndpoint>{mPaletteSource->first} : std::nullopt};
        const auto Actions{Schema.ListNodeActions(View, Source)};

        if (const auto Selected{mPalette.Draw(Actions)}) {
            Edit = FCreateNode{Actions[*Selected].mKey, mPalettePosition, Source, mPaletteSource ? mPaletteSource->second : EPinDirection::Output};
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    Canvas::Resume();

    if (Canvas::BeginDelete()) {
        FDeleteSelection Delete{};
        FNodeId Node{};
        FLinkId Link{};

        while (Canvas::QueryDeletedNode(&Node)) {
            const FNodeView* Value{FindNode(View, Node)};

            if (!Edit && Value != nullptr && Value->mDeletable) {
                if (Canvas::AcceptDeletedItem(false)) {
                    Delete.mItems.emplace_back(Node);
                }
            } else {
                Canvas::RejectDeletedItem();
            }
        }

        while (Canvas::QueryDeletedLink(&Link)) {
            const FLinkView* Value{FindLink(View, Link)};

            if (!Edit && Value != nullptr && Value->mDeletable) {
                if (Canvas::AcceptDeletedItem(false)) {
                    Delete.mItems.emplace_back(Link);
                }
            } else {
                Canvas::RejectDeletedItem();
            }
        }

        if (!Delete.mItems.empty()) {
            Edit = std::move(Delete);
        }
    }

    Canvas::EndDelete();

    return Edit;
}
