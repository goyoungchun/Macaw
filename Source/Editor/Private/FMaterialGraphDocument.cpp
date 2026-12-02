#include "FMaterialGraphDocument.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

using namespace Asset;
using namespace Editor;
using namespace TGL;

namespace {
    struct FExpressionDefinition {
        const char* mName{};
        const char* mCategory{};
        Uint32 mInputs{};
        Uint32 mOutputs{1};
    };

    constexpr FNodeId MaterialOutput{0x80000000u};
    constexpr Uint32 FirstInput{4};
    constexpr Core::TStaticArray<FExpressionDefinition, 8> Expressions{{
        {"Constant", "Values", 0, 1},
        {"Scalar Parameter", "Parameters", 0, 1},
        {"Vector Parameter", "Parameters", 0, 3},
        {"Texture Coordinate", "Textures", 0, 1},
        {"Texture Sample", "Textures", 1, 3},
        {"Add", "Math", 2, 1},
        {"Multiply", "Math", 2, 1},
        {"Component Mask", "Math", 1, 1}
    }};
    constexpr Core::TStaticArray<const char*, 16> Masks{"", "R", "G", "RG", "B", "RB", "GB", "RGB", "A", "RA", "GA", "RGA", "BA", "RBA", "GBA", "RGBA"};
    constexpr Core::TStaticArray<const char*, 4> Components{"Float", "Float2", "Float3", "Float4"};
    constexpr Core::TStaticArray<const char*, 4> Channels{"X", "Y", "Z", "W"};

    FMaterialExpression* FindExpression(FMaterialGraph& Graph, FNodeId Id) {
        const auto Found{std::ranges::find(Graph.mExpressions, Id.Get(), &FMaterialExpression::mId)};

        return Found == Graph.mExpressions.end() ? nullptr : &*Found;
    }

    FMaterialExpressionInput* FindInput(FMaterialGraph& Graph, const FPinRef& Pin) {
        if (Pin.mPin.Get() < FirstInput || Pin.mPin.Get() > FirstInput + 1) {
            return nullptr;
        }

        const auto Index{Pin.mPin.Get() - FirstInput};

        if (Pin.mNode == MaterialOutput) {
            return Index == 0 ? &Graph.mBaseColor : &Graph.mEmissive;
        }

        FMaterialExpression* Expression{FindExpression(Graph, Pin.mNode)};

        return Expression != nullptr && Index < Expressions[static_cast<Uint32>(Expression->mType)].mInputs ? &Expression->mInputs[Index] : nullptr;
    }

    bool Validate(const FMaterialGraph& Graph, Core::FString& Error) {
        FMaterialGraphProgram Program{};
        Uint32 Expression{};

        return Graph.Build(Program, Error, Expression);
    }

    bool TryConnect(FMaterialGraph& Graph, const FPinRef& From, const FPinRef& To, Core::FString& Error) {
        FMaterialExpressionInput* Target{FindInput(Graph, To)};

        if (Target == nullptr || From.mNode == MaterialOutput) {
            Error = "Connect an expression output to an input.";

            return false;
        }

        const FMaterialExpressionInput Previous{*Target};
        *Target = {static_cast<Uint32>(From.mNode.Get()), static_cast<Uint32>(From.mPin.Get())};

        if (!Validate(Graph, Error)) {
            *Target = Previous;

            return false;
        }

        return true;
    }

    void AppendLink(std::vector<FLinkView>& Links, const FMaterialExpressionInput& Connection, FNodeId Target, Uint32 Index) {
        if (Connection.mExpression != 0) {
            const FLinkId Id{Target.Get() * 2 + Index + 1};
            Links.push_back({Id, FPinRef{{Connection.mExpression}, {Connection.mOutput}}, FPinRef{Target, {FirstInput + Index}}});
        }
    }

    FPropertyView MakeProperty(const char* Name, FPropertyValue Value) {
        FPropertyView Property{Name, Name, std::move(Value)};
        Property.mShowInNode = false;

        return Property;
    }

    FNodeView MakeNode(const FMaterialExpression& Expression) {
        const FExpressionDefinition& Definition{Expressions[static_cast<Uint32>(Expression.mType)]};
        FNodeView Node{{Expression.mId}, {Expression.mX, Expression.mY}, Definition.mName, Expression.mName};

        for (Uint32 Index{}; Index < Definition.mInputs; ++Index) {
            const bool IsUV{Expression.mType == EMaterialExpression::TextureSample};
            const char* Label{IsUV ? "UV" : Expression.mType == EMaterialExpression::ComponentMask ? "Input" : Index == 0 ? "A" : "B"};
            const char* Default{IsUV ? "UV0" : Expression.mType == EMaterialExpression::Multiply ? "1" : "0"};
            Node.mPins.push_back({{FirstInput + Index}, EPinDirection::Input, Label, IsUV ? "Float2" : "Number", FPropertyValue{std::string{Default}}});
        }

        if (Definition.mOutputs == 3) {
            Node.mPins.push_back({{1}, EPinDirection::Output, "RGB", "Float3"});
            Node.mPins.push_back({{2}, EPinDirection::Output, "A", "Float"});
            Node.mPins.push_back({{3}, EPinDirection::Output, "RGBA", "Float4"});
        } else {
            const char* Type{Expression.mType == EMaterialExpression::Constant ? Components[Expression.mComponents - 1] : Expression.mType == EMaterialExpression::ScalarParameter ? "Float" : Expression.mType == EMaterialExpression::TextureCoordinate ? "Float2" : "Number"};
            Node.mPins.push_back({{1}, EPinDirection::Output, "Value", Type});
        }

        if (Expression.mType == EMaterialExpression::Constant) {
            FPropertyView Property{MakeProperty("Components", std::string{Components[Expression.mComponents - 1]})};
            Property.mOptions.assign(Components.begin(), Components.end());
            Node.mProperties.push_back(std::move(Property));
        }

        if (Expression.mType == EMaterialExpression::ScalarParameter || Expression.mType == EMaterialExpression::VectorParameter) {
            Node.mProperties.push_back(MakeProperty("Name", Expression.mName));
        }

        if (Expression.mType == EMaterialExpression::Constant || Expression.mType == EMaterialExpression::ScalarParameter || Expression.mType == EMaterialExpression::VectorParameter) {
            const auto Values{Expression.mValue.ToArray()};
            const Uint32 Count{Expression.mType == EMaterialExpression::VectorParameter ? 4u : Expression.mComponents};

            for (Uint32 Index{}; Index < Count; ++Index) {
                FPropertyView Property{MakeProperty(Channels[Index], static_cast<double>(Values[Index]))};
                Property.mNumeric = FNumericEditor{0.0, 0.0, 0.01f};
                Node.mProperties.push_back(std::move(Property));
            }
        }

        if (Expression.mType == EMaterialExpression::TextureSample) {
            FPropertyView Property{MakeProperty("Texture", Expression.mTexture.IsValid() ? Expression.mTexture.ToString() : Core::FString{})};
            Property.mCustomEditor = "Texture";
            Node.mProperties.push_back(std::move(Property));
        }

        if (Expression.mType == EMaterialExpression::ComponentMask) {
            FPropertyView Property{MakeProperty("Channels", std::string{Masks[Expression.mMask]})};
            Property.mOptions.assign(Masks.begin() + 1, Masks.end());
            Node.mProperties.push_back(std::move(Property));
        }

        return Node;
    }
}

FMaterialGraphDocument::FMaterialGraphDocument(const FMaterialGraph& Graph)
    : FGraphSchema{static_cast<const FGraphSnapshot&>(*this)},
      mGraph{Graph} {
    for (const FMaterialExpression& Expression : mGraph.mExpressions) {
        mNextId = std::max(mNextId, Expression.mId + 1);
    }

    Refresh();
}

const FMaterialGraph& FMaterialGraphDocument::GetGraph() const {
    return mGraph;
}

void FMaterialGraphDocument::SetDiagnostic(Uint32 Expression, const Core::FString& Error) {
    mDiagnostic = Error.empty() ? std::nullopt : std::optional<FDiagnostic>{{Expression == FMaterialGraph::OutputId ? MaterialOutput : FNodeId{Expression}, Error}};
}

std::vector<FDiagnostic> FMaterialGraphDocument::ValidateDocument(const FGraphView&) const {
    return mDiagnostic ? std::vector<FDiagnostic>{*mDiagnostic} : std::vector<FDiagnostic>{};
}

std::vector<FNodeAction> FMaterialGraphDocument::CollectNodeActions(const FGraphView&, const std::optional<FEndpoint>&, const FPinView* FromPin) const {
    std::vector<FNodeAction> Actions{};

    for (const FExpressionDefinition& Definition : Expressions) {
        if (FromPin == nullptr || FromPin->mDirection == EPinDirection::Input || Definition.mInputs != 0) {
            Actions.push_back({Definition.mName, Definition.mName, Definition.mCategory});
        }
    }

    return Actions;
}

bool FMaterialGraphDocument::ArePinTypesCompatible(const FPinView&, const FPinView&) const {
    return true;
}

FConnectionResult FMaterialGraphDocument::CheckConnectionRules(const FGraphView&, const FConnect& Connection) const {
    FMaterialGraph Candidate{mGraph};
    Core::FString Error{};

    if (!TryConnect(Candidate, std::get<FPinRef>(Connection.mFrom), std::get<FPinRef>(Connection.mTo), Error)) {
        return {EConnection::Reject, std::move(Error)};
    }

    return {EConnection::Allow};
}

FEditResult FMaterialGraphDocument::ApplyEdit(const FCreateNode& Edit) {
    const auto Definition{std::ranges::find(Expressions, Edit.mAction, &FExpressionDefinition::mName)};

    if (Definition == Expressions.end() || mGraph.mExpressions.size() >= FMaterialGraph::MaxExpressions || mNextId >= MaterialOutput.Get()) {
        return {EEditStatus::Rejected, "Cannot add more material expressions."};
    }

    FMaterialExpression Expression{};
    Expression.mId = mNextId++;
    Expression.mType = static_cast<EMaterialExpression>(Definition - Expressions.begin());
    Expression.mX = Edit.mPosition.mX;
    Expression.mY = Edit.mPosition.mY;

    if (Expression.mType == EMaterialExpression::ScalarParameter || Expression.mType == EMaterialExpression::VectorParameter) {
        Expression.mName = "Parameter" + std::to_string(Expression.mId);

        while (std::ranges::find(mGraph.mExpressions, Expression.mName, &FMaterialExpression::mName) != mGraph.mExpressions.end()) {
            Expression.mName += "_";
        }
    }

    mGraph.mExpressions.push_back(std::move(Expression));
    const FNodeId Created{mGraph.mExpressions.back().mId};
    Core::FString Error{};

    if (Edit.mConnectFrom) {
        const FPinRef Existing{std::get<FPinRef>(*Edit.mConnectFrom)};
        const bool FromOutput{Edit.mConnectDirection == EPinDirection::Output};
        const Uint32 Count{FromOutput ? Definition->mInputs : Definition->mOutputs};

        for (Uint32 Index{}; Index < Count; ++Index) {
            const FPinRef NewPin{Created, {FromOutput ? FirstInput + Index : Index + 1}};

            if (TryConnect(mGraph, FromOutput ? Existing : NewPin, FromOutput ? NewPin : Existing, Error)) {
                Error.clear();

                break;
            }
        }
    }

    return {EEditStatus::Applied, std::move(Error), Created};
}

FEditResult FMaterialGraphDocument::ApplyEdit(const FConnect& Edit) {
    Core::FString Error{};

    if (!TryConnect(mGraph, std::get<FPinRef>(Edit.mFrom), std::get<FPinRef>(Edit.mTo), Error)) {
        return {EEditStatus::Rejected, std::move(Error)};
    }

    return {EEditStatus::Applied};
}

FEditResult FMaterialGraphDocument::ApplyEdit(const FMoveNodes& Edit) {
    for (const FMoveNode& Move : Edit.mMoves) {
        if (Move.mNode == MaterialOutput) {
            mGraph.mOutputX = Move.mPosition.mX;
            mGraph.mOutputY = Move.mPosition.mY;
        } else if (FMaterialExpression* Expression{FindExpression(mGraph, Move.mNode)}) {
            Expression->mX = Move.mPosition.mX;
            Expression->mY = Move.mPosition.mY;
        }
    }

    return {EEditStatus::Applied};
}

FEditResult FMaterialGraphDocument::ApplyEdit(const FDeleteSelection& Edit) {
    const FGraphView View{ReadView()};

    for (const FSelectionItem& Item : Edit.mItems) {
        if (const auto* LinkId{std::get_if<FLinkId>(&Item)}) {
            if (const FLinkView* Link{FindLink(View, *LinkId)}) {
                if (FMaterialExpressionInput* Target{FindInput(mGraph, std::get<FPinRef>(Link->mTo))}) {
                    *Target = {};
                }
            }
        }
    }

    for (const FSelectionItem& Item : Edit.mItems) {
        const auto* NodeId{std::get_if<FNodeId>(&Item)};

        if (NodeId == nullptr || *NodeId == MaterialOutput) {
            continue;
        }

        for (const FLinkView& Link : View.mLinks) {
            if (std::get<FPinRef>(Link.mFrom).mNode == *NodeId) {
                if (FMaterialExpressionInput* Target{FindInput(mGraph, std::get<FPinRef>(Link.mTo))}) {
                    if (Target->mExpression == NodeId->Get()) {
                        *Target = {};
                    }
                }
            }
        }

        std::erase_if(mGraph.mExpressions, [NodeId](const FMaterialExpression& Expression) {
            return Expression.mId == NodeId->Get();
        });
    }

    return {EEditStatus::Applied};
}

FEditResult FMaterialGraphDocument::ApplyEdit(const FSetProperty& Edit) {
    const FNodeId Node{std::get<FNodeId>(Edit.mItem)};

    if (Node == MaterialOutput) {
        mGraph.mTwoSided = std::get<bool>(Edit.mValue);

        return {EEditStatus::Applied};
    }

    FMaterialExpression* Expression{FindExpression(mGraph, Node)};
    FMaterialExpression Updated{*Expression};

    if (Edit.mKey == "Name") {
        Updated.mName = std::get<std::string>(Edit.mValue);
    } else if (Edit.mKey == "Components") {
        const auto Found{std::ranges::find(Components, std::get<std::string>(Edit.mValue))};
        Updated.mComponents = static_cast<Uint32>(Found - Components.begin() + 1);
    } else if (Edit.mKey == "Channels") {
        const auto Found{std::ranges::find(Masks, std::get<std::string>(Edit.mValue))};
        Updated.mMask = static_cast<Uint32>(Found - Masks.begin());
    } else if (Edit.mKey == "Texture") {
        const std::string& Guid{std::get<std::string>(Edit.mValue)};
        Updated.mTexture = Core::FGuid::Null();

        if (!Guid.empty() && !Core::FGuid::Parse(Guid, Updated.mTexture)) {
            return {EEditStatus::Rejected, "Invalid texture reference."};
        }
    } else {
        const auto Found{std::ranges::find(Channels, Edit.mKey)};
        const double Value{std::get<double>(Edit.mValue)};

        if (Found == Channels.end() || !std::isfinite(Value) || std::abs(Value) > std::numeric_limits<float>::max()) {
            return {EEditStatus::Rejected, "Enter a finite float value."};
        }

        auto Values{Updated.mValue.ToArray()};
        Values[Found - Channels.begin()] = static_cast<float>(Value);
        Updated.mValue = {Values[0], Values[1], Values[2], Values[3]};
    }

    std::swap(*Expression, Updated);
    Core::FString Error{};

    if (!Validate(mGraph, Error)) {
        std::swap(*Expression, Updated);

        return {EEditStatus::Rejected, std::move(Error)};
    }

    return {EEditStatus::Applied};
}

FEditResult FMaterialGraphDocument::ApplyEdit(const FDisconnectInputs& Edit) {
    for (Uint32 Index{}; Index < 2; ++Index) {
        if (FMaterialExpressionInput* Input{FindInput(mGraph, {Edit.mNode, {FirstInput + Index}})}) {
            *Input = {};
        }
    }

    return {EEditStatus::Applied};
}

void FMaterialGraphDocument::Refresh() {
    std::vector<FNodeView> Nodes{};
    std::vector<FLinkView> Links{};
    FNodeView Output{MaterialOutput, {mGraph.mOutputX, mGraph.mOutputY}, "Material Output"};
    Output.mDeletable = false;
    Output.mPins.push_back({{FirstInput}, EPinDirection::Input, "Base Color", "Float3", FPropertyValue{std::string{"White"}}});
    Output.mPins.push_back({{FirstInput + 1}, EPinDirection::Input, "Emissive", "Float3", FPropertyValue{std::string{"Black"}}});
    Output.mProperties.push_back(MakeProperty("Two Sided", mGraph.mTwoSided));
    Nodes.push_back(std::move(Output));
    AppendLink(Links, mGraph.mBaseColor, MaterialOutput, 0);
    AppendLink(Links, mGraph.mEmissive, MaterialOutput, 1);

    for (const FMaterialExpression& Expression : mGraph.mExpressions) {
        Nodes.push_back(MakeNode(Expression));

        for (Uint32 Index{}; Index < Expression.mInputs.size(); ++Index) {
            AppendLink(Links, Expression.mInputs[Index], {Expression.mId}, Index);
        }
    }

    Replace(std::move(Nodes), std::move(Links));
}
