/**
 * @file NodeBuilder.cpp
 * @brief 노드 하나를 헤더 → 핀 행 → 본문 순서로 그립니다.
 * @ingroup TGL
 */

#include "TGL/NodeBuilder.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace TGL {

    /**
     * @brief 노드 하나를 헤더 → 핀 행 → 본문 순서로 그립니다.
     */
    namespace {

        /**
         * @brief 노드 핀 아이콘 크기(픽셀)입니다.
         */
        constexpr float IconSize{ 13.0f };

        /**
         * @brief 핀 아이콘과 이름 사이 간격(픽셀)입니다.
         */
        constexpr float IconSpacing{ 5.0f };

        /**
         * @brief 노드 머리글 내부 여백(픽셀)입니다.
         */
        constexpr float HeaderInset{ 2.0f };

        constexpr float TitleScale{ 1.12f };
        constexpr float DefaultValuePadding{ 5.0f };
        constexpr float MinDefaultValueWidth{ 24.0f };

        /**
         * @brief 노드 속성 열 사이 간격(픽셀)입니다.
         */
        constexpr float PropertySpacing{14.0f};

        /**
         * @brief 노드 제목의 표시 색상입니다.
         */
        constexpr ImVec4 TitleColor{0.94f, 0.96f, 1.0f, 1.0f};

        /**
         * @brief 노드 보조 정보의 표시 색상입니다.
         */
        constexpr ImVec4 SecondaryColor{ 0.67f, 0.71f, 0.77f, 1.0f };

        /**
         * @brief 노드 값의 표시 색상입니다.
         */
        constexpr ImVec4 ValueColor{0.86f, 0.90f, 0.96f, 1.0f};

        /**
         * @brief 변수에 연결된 속성의 강조 색상입니다.
         */
        constexpr ImVec4 BindingColor{0.50f, 0.81f, 1.0f, 1.0f};

        /**
         * @brief 핀 이름과 아이콘을 함께 표시할 너비를 계산합니다.
         * @param Label UI 항목의 표시 이름입니다.
         * @return 필요한 너비(픽셀)입니다.
         */
        float PinWidth(const char* Label) {
            return ImGui::CalcTextSize(Label).x + (Label[0] != 0 ? IconSpacing : 0.0f) + IconSize;
        }

        float PinRowHeight() {
            return std::max(IconSize, ImGui::GetTextLineHeight() + 4.0f);
        }

        float DefaultValueWidth(const char* Value) {
            return std::max(MinDefaultValueWidth, ImGui::CalcTextSize(Value).x + DefaultValuePadding * 2.0f);
        }

        void DrawPinText(const char* Label, bool Connected) {
            const ImVec2 Position{ ImGui::GetCursorScreenPos() };
            const ImVec2 Size{ ImGui::CalcTextSize(Label) };
            const float RowHeight{ std::max(PinRowHeight(), Size.y) };

            ImGui::Dummy({ Size.x, RowHeight });
            ImGui::GetWindowDrawList()->AddText({ Position.x, Position.y + (RowHeight - Size.y) * 0.5f }, ImGui::GetColorU32(Connected ? ValueColor : SecondaryColor), Label);
        }

        void DrawDefaultValue(const char* Value) {
            const ImVec2 Position{ ImGui::GetCursorScreenPos() };
            const ImVec2 TextSize{ ImGui::CalcTextSize(Value) };
            const float Width{ DefaultValueWidth(Value) };
            const float RowHeight{ std::max(PinRowHeight(), TextSize.y + 4.0f) };
            const ImVec2 Top{ Position.x, Position.y + 0.5f };
            const ImVec2 Bottom{ Position.x + Width, Position.y + RowHeight - 0.5f };
            ImDrawList* Draw{ ImGui::GetWindowDrawList() };
            const TGL::Canvas::Style& Style{ TGL::Canvas::GetStyle() };

            ImGui::Dummy({ Width, RowHeight });
            Draw->AddRectFilled(Top, Bottom, ImGui::GetColorU32(Style.mNodeFieldBackground), 3.0f);
            Draw->AddRect(Top, Bottom, ImGui::GetColorU32(Style.mNodeFieldBorder), 3.0f);
            Draw->AddText({ Position.x + (Width - TextSize.x) * 0.5f, Position.y + (RowHeight - TextSize.y) * 0.5f }, ImGui::GetColorU32(ValueColor), Value);
        }
    }

    void FNodeBuilder::FitHeader(const char* Title, const char* Type) {
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * TitleScale);
        FitText(Title, HeaderInset * 2.0f);
        ImGui::PopFont();
        FitText(Type, HeaderInset * 2.0f);
    }

    void FNodeBuilder::FitText(const char* Text, float Padding) {
        mWidth = std::max(mWidth, ImGui::CalcTextSize(Text).x + Padding);
    }

    void FNodeBuilder::FitPins(const char* Input, const char* Output, const char* DefaultValue) {
        const float InputWidth{ Input != nullptr ? PinWidth(Input) : 0.0f };
        const float OutputWidth{ Output != nullptr ? PinWidth(Output) : 0.0f };
        const float ValueWidth{ Input != nullptr && DefaultValue != nullptr ? DefaultValueWidth(DefaultValue) + IconSpacing : 0.0f };
        const float Spacing{ Input != nullptr && Output != nullptr ? 14.0f : 0.0f };

        mInputWidth = std::max(mInputWidth, InputWidth + ValueWidth);
        mOutputWidth = std::max(mOutputWidth, OutputWidth);
        mWidth = std::max(mWidth, InputWidth + ValueWidth + Spacing + OutputWidth);
    }

    void FNodeBuilder::FitProperty(const char* Label, const char* Value, float ValuePadding) {
        mLabelWidth = std::max(mLabelWidth, ImGui::CalcTextSize(Label).x);
        mValueWidth = std::max(mValueWidth, ImGui::CalcTextSize(Value).x + ValuePadding);
        mWidth = std::max(mWidth, mLabelWidth + PropertySpacing + mValueWidth);
    }

    void FNodeBuilder::FitColumns(float InputMinimum, float OutputMinimum) {
        constexpr float ColumnGap{16.0f};
        const float InputWidth{std::max({InputMinimum, mInputWidth, mLabelWidth + PropertySpacing + mValueWidth})};
        const float OutputWidth{std::max(OutputMinimum, mOutputWidth)};
        mOutputSpace = OutputWidth > 0.0f ? ColumnGap + OutputWidth : 0.0f;
        mWidth = std::max(mWidth, InputWidth + mOutputSpace);
    }

    void FNodeBuilder::Begin(TGL::Canvas::NodeId Id, float MinWidth, bool Movable) {
        mWidth = std::ceil(std::max(mWidth, MinWidth));
        TGL::Canvas::BeginNode(Id, Movable);
        mStartX = ImGui::GetCursorPosX();
        mStartScreenX = ImGui::GetCursorScreenPos().x;
    }

    void FNodeBuilder::Header(const char* Title, const char* Type, const ImVec4* Accent) {
        const ImVec2 Position{ ImGui::GetCursorScreenPos() };
        const std::string_view TypeName{ Type };
        const ImVec4 Color{ Accent != nullptr ? *Accent : TGL::Canvas::GetStyle().mNodeAccent };
        ImDrawList* Draw{ ImGui::GetWindowDrawList() };

        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * TitleScale);
        const float TitleHeight{ std::max(ImGui::GetTextLineHeight(), ImGui::CalcTextSize(Title).y) };
        Draw->AddText({ Position.x + HeaderInset, Position.y }, ImGui::GetColorU32(TitleColor), Title);
        ImGui::PopFont();

        float Height{ TitleHeight + 5.0f };
        if (!TypeName.empty() && TypeName != Title) {
            Draw->AddText({ Position.x + HeaderInset, Position.y + TitleHeight + 2.0f }, ImGui::GetColorU32(SecondaryColor), Type);
            Height += ImGui::CalcTextSize(Type).y + 2.0f;
        }

        ImGui::Dummy({ mWidth, Height });
        TGL::Canvas::SetNodeHeader(Position.y + Height, Color);
    }

    void FNodeBuilder::InputPin(TGL::Canvas::PinId Id, const char* Label, bool Connected, const ImVec4& Color, const char* DefaultValue, bool Transition) {
        ImGui::SetCursorPosX(mStartX);
        const float Width{PinWidth(Label) + (DefaultValue != nullptr ? IconSpacing + DefaultValueWidth(DefaultValue) : 0.0f)};
        const ImVec2 Anchor{BeginPinRow(Id, Canvas::PinKind::Input, Width)};
        PinIcon(Anchor, Canvas::PinKind::Input, Connected, Color, Transition);

        if (Label[0] != 0) {
            ImGui::SameLine(0.0f, IconSpacing);
            DrawPinText(Label, Connected);
        }

        if (DefaultValue != nullptr) {
            ImGui::SameLine(0.0f, IconSpacing);
            DrawDefaultValue(DefaultValue);
        }

        TGL::Canvas::EndPin();
    }

    void FNodeBuilder::OutputPin(TGL::Canvas::PinId Id, const char* Label, bool Connected, const ImVec4& Color, bool SameLine, bool Transition) {
        const float Width{PinWidth(Label)};
        float X{mStartX + mWidth - Width};

        if (SameLine) {
            ImGui::SameLine(0.0f, 0.0f);
            X = std::max(X, ImGui::GetCursorPosX());
        }

        ImGui::SetCursorPosX(X);
        const ImVec2 Anchor{BeginPinRow(Id, Canvas::PinKind::Output, Width)};
        if (Label[0] != 0) {
            DrawPinText(Label, Connected);
            ImGui::SameLine(0.0f, IconSpacing);
        }

        PinIcon(Anchor, Canvas::PinKind::Output, Connected, Color, Transition);
        TGL::Canvas::EndPin();
    }

    void FNodeBuilder::BeginBody() {
        const ImVec2 Position{ImGui::GetCursorScreenPos()};

        ImGui::GetWindowDrawList()->AddLine({Position.x, Position.y + 2.0f}, {Position.x + mWidth, Position.y + 2.0f}, ImGui::GetColorU32(ImVec4{0.40f, 0.48f, 0.61f, 0.28f}));
        ImGui::Dummy({mWidth, 6.0f});
    }

    void FNodeBuilder::DrawText(const char* Text, const ImVec4& Color) const {
        const ImVec2 Position{ImGui::GetCursorScreenPos()};
        const ImVec2 Size{ImGui::CalcTextSize(Text)};

        ImGui::Dummy(Size);
        ImGui::GetWindowDrawList()->AddText(Position, ImGui::GetColorU32(Color), Text);
    }

    void FNodeBuilder::DrawProperty(const char* Label, const char* Value, bool Bound) const {
        const ImVec2 Position{ImGui::GetCursorScreenPos()};
        const float ValueOffset{(mLabelWidth + PropertySpacing)};
        const float Height{std::max(ImGui::CalcTextSize(Label).y, ImGui::CalcTextSize(Value).y)};
        ImDrawList* DrawList{ImGui::GetWindowDrawList()};

        ImGui::Dummy({mWidth - mOutputSpace, Height});
        DrawList->AddText(Position, ImGui::GetColorU32(SecondaryColor), Label);
        DrawList->AddText({Position.x + ValueOffset, Position.y}, ImGui::GetColorU32(Bound ? BindingColor : ValueColor), Value);
    }

    void FNodeBuilder::BeginPropertyInput(const char* Label) const {
        ImGui::SetCursorPosX(mStartX);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(SecondaryColor, "%s", Label);
        ImGui::SameLine(0.0f, PropertySpacing);
        const float X{std::max(ImGui::GetCursorPosX(), mStartX + mLabelWidth + PropertySpacing)};
        ImGui::SetCursorPosX(X);
        ImGui::SetNextItemWidth(std::max(40.0f, mWidth - mOutputSpace - (X - mStartX)));
    }

    void FNodeBuilder::DrawPreview(ImTextureID Texture, const char* Placeholder, float Size, bool AlignRight) const {
        const float X{mStartScreenX + (AlignRight ? mWidth - Size : 0.0f)};
        const ImVec2 Min{X, ImGui::GetCursorScreenPos().y};
        const ImVec2 Max{Min.x + Size, Min.y + Size};
        ImGui::SetCursorScreenPos(Min);
        ImGui::Dummy({Size, Size});
        ImDrawList* DrawList{ImGui::GetWindowDrawList()};

        if (Texture != ImTextureID_Invalid) {
            DrawList->AddImage(ImTextureRef{Texture}, Min, Max);
        } else {
            const ImVec2 TextSize{ImGui::CalcTextSize(Placeholder)};
            const Canvas::Style& Style{Canvas::GetStyle()};
            DrawList->AddRectFilled(Min, Max, ImGui::GetColorU32(Style.mNodeFieldBackground), 3.0f);
            DrawList->AddText({Min.x + (Size - TextSize.x) * 0.5f, Min.y + (Size - TextSize.y) * 0.5f}, ImGui::GetColorU32(ImGuiCol_TextDisabled), Placeholder);
        }
    }

    void FNodeBuilder::DrawAdvancedOptions(bool& Open) const {
        const float Height{ImGui::GetFrameHeight()};
        const ImVec2 Position{mStartScreenX, ImGui::GetCursorScreenPos().y};
        ImGui::SetCursorScreenPos(Position);
        if (ImGui::InvisibleButton("##AdvancedOptions", {mWidth, Height}, ImGuiButtonFlags_EnableNav)) {
            Open = !Open;
        }

        const bool Hovered{ImGui::IsItemHovered()};
        const ImVec2 Center{Position.x + mWidth * 0.5f, Position.y + Height * 0.5f};
        const float HalfWidth{ImGui::GetFontSize() * 0.40f};
        const float HalfHeight{HalfWidth * (Open ? -0.5f : 0.5f)};
        const ImVec2 Points[]{{Center.x - HalfWidth, Center.y - HalfHeight}, {Center.x, Center.y + HalfHeight}, {Center.x + HalfWidth, Center.y - HalfHeight}};
        ImDrawList* DrawList{ImGui::GetWindowDrawList()};
        if (Hovered) {
            DrawList->AddRectFilled(Position, {Position.x + mWidth, Position.y + Height}, ImGui::GetColorU32(ImGuiCol_HeaderHovered, 0.35f), 3.0f);
        }

        DrawList->AddPolyline(Points, 3, ImGui::GetColorU32(Hovered ? ImGuiCol_Text : ImGuiCol_TextDisabled), ImDrawFlags_None, 1.7f);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            constexpr char Tooltip[]{"Advanced options"};
            const bool MouseHovered{ImGui::IsItemHovered(ImGuiHoveredFlags_NoNavOverride)};
            const ImVec2 ScreenCenter{Canvas::ToScreen(Center)};
            Canvas::Suspend();
            const ImVec2 Anchor{MouseHovered ? ImGui::GetMousePos() : ScreenCenter};
            const ImVec2 TextSize{ImGui::CalcTextSize(Tooltip)};
            const ImVec2 Padding{ImGui::GetStyle().WindowPadding};
            const ImGuiViewport& Viewport{*ImGui::GetWindowViewport()};
            const float Gap{ImGui::GetFontSize() * 0.75f};
            const bool PlaceLeft{Anchor.x + Gap + TextSize.x + Padding.x * 2.0f > Viewport.WorkPos.x + Viewport.WorkSize.x};
            const bool PlaceAbove{Anchor.y + Gap + TextSize.y + Padding.y * 2.0f > Viewport.WorkPos.y + Viewport.WorkSize.y};
            ImGui::SetNextWindowPos({Anchor.x + (PlaceLeft ? -Gap : Gap), Anchor.y + (PlaceAbove ? -Gap : Gap)}, ImGuiCond_Always, {PlaceLeft ? 1.0f : 0.0f, PlaceAbove ? 1.0f : 0.0f});
            ImGui::SetTooltip("%s", Tooltip);
            Canvas::Resume();
        }
    }

    void FNodeBuilder::End() {
        TGL::Canvas::EndNode();
    }

    float FNodeBuilder::GetWidth() const {
        return mWidth;
    }

    void FNodeBuilder::DrawValueNode(TGL::Canvas::NodeId Node, TGL::Canvas::PinId Pin, const char* Title, const char* Type, const char* Value, bool Connected, const ImVec4& Color) {
        TGL::FNodeBuilder Builder{};

        Builder.FitHeader(Title, Type);
        Builder.FitPins(nullptr, Value);
        Builder.Begin(Node, 125.0f);
        Builder.Header(Title, Type);
        Builder.OutputPin(Pin, Value, Connected, Color, false);
        Builder.End();
    }

    ImVec2 FNodeBuilder::BeginPinRow(Canvas::PinId Id, Canvas::PinKind Kind, float Width) const {
        constexpr float HitRadius{13.0f};
        constexpr float HorizontalInset{3.0f};
        constexpr float VerticalInset{1.0f};
        const ImVec2 Position{ImGui::GetCursorScreenPos()};
        const Canvas::Style& Style{Canvas::GetStyle()};
        const bool Input{Kind == Canvas::PinKind::Input};
        const float RowHeight{PinRowHeight()};
        const float Edge{Input ? mStartScreenX - Style.mNodePadding.x : mStartScreenX + mWidth + Style.mNodePadding.z};
        const ImVec2 Anchor{Edge, Position.y + RowHeight * 0.5f};
        ImVec2 Min{Edge - HitRadius, Position.y};
        ImVec2 Max{Edge + HitRadius, Position.y + RowHeight};

        Canvas::BeginPin(Id, Kind);
        if (Style.mPinHoverStyle == Canvas::EPinHoverStyle::Row) {
            const float Left{Input ? Edge + HorizontalInset : Position.x - HorizontalInset};
            const float Right{Input ? Position.x + Width + HorizontalInset : Edge - HorizontalInset};
            Min.x = std::min(Min.x, Left);
            Max.x = std::max(Max.x, Right);

            if (Canvas::IsPinHovered()) {
                const ImU32 Color{ImGui::GetColorU32(Input ? IM_COL32(190, 190, 190, 50) : IM_COL32(255, 255, 255, 105))};
                const ImU32 Transparent{Color & ~IM_COL32_A_MASK};
                const ImU32 LeftColor{Input ? Color : Transparent};
                const ImU32 RightColor{Input ? Transparent : Color};
                ImGui::GetWindowDrawList()->AddRectFilledMultiColor({Left, Min.y + VerticalInset}, {Right, Max.y - VerticalInset}, LeftColor, RightColor, RightColor, LeftColor);
            }
        }

        // 핀 영역과 링크가 시작하는 점을 아이콘으로 정해, 링크가 노드 옆 가장자리에서 나가게 합니다.
        Canvas::PinRect(Min, Max, Anchor);

        return Anchor;
    }

    void FNodeBuilder::PinIcon(ImVec2 Anchor, Canvas::PinKind Kind, bool Connected, const ImVec4& Color, bool Transition) const {
        constexpr float Radius{ 4.75f };
        const float Inward{Kind == Canvas::PinKind::Input ? 1.0f : -1.0f};
        const float RowHeight{PinRowHeight()};
        const ImVec2 Center{Anchor.x + Inward * 7.5f, Anchor.y};
        ImDrawList* Draw{ ImGui::GetWindowDrawList() };
        const ImU32 IconColor{ ImGui::GetColorU32(ImVec4{ Color.x, Color.y, Color.z, Color.w * (Connected ? 1.0f : 0.80f) }) };

        ImGui::Dummy({ IconSize, RowHeight });

        TGL::Canvas::SetPinHoverVisual(Center, Radius, ImGui::GetColorU32({ Color.x, Color.y, Color.z, Color.w * 0.48f }), Transition);
        Draw->AddLine(Anchor, { Center.x - Inward * Radius, Center.y }, IconColor, 1.5f);

        if (Transition) {
            const ImVec2 Points[]{{ Center.x, Center.y - Radius }, { Center.x + Radius, Center.y }, { Center.x, Center.y + Radius }, { Center.x - Radius, Center.y }};

            if (Connected) {
                Draw->AddConvexPolyFilled(Points, 4, IconColor);
            } else {
                Draw->AddPolyline(Points, 4, IconColor, 1.5f, ImDrawFlags_Closed);
            }
        } else if (Connected) {
            Draw->AddCircleFilled(Center, Radius, IconColor);
        } else {
            Draw->AddCircle(Center, Radius, IconColor, 0, 1.5f);
        }
    }

}
