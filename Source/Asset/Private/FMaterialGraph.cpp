#include "Asset/FMaterialGraph.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <format>
#include <utility>

using namespace Asset;

namespace {
    class FMaterialGraphBuilder {
    private:
        struct FExpressionState {
            const FMaterialExpression* mExpression{};
            Uint32 mOperation{};
            Core::TStaticArray<Uint32, 6> mOutputs{};
            bool mVisiting{};
        };

    public:
        FMaterialGraphBuilder(const FMaterialGraph& Graph, Core::FString& Error, Uint32& ErrorExpression);

    public:
        bool Build(FMaterialGraphProgram& Program);

    private:
        Uint32 Fail(Uint32 Id, Core::FString Message);
        Uint32 Append(const FMaterialGraphOperation& Operation);
        Uint32 Width(Uint32 Operation) const;
        Uint32 Resolve(const FMaterialExpressionInput& Input);
        Uint32 Visit(FExpressionState& State);
        Uint32 Emit(const FMaterialExpression& Expression);
        Uint32 MaterialInput(const FMaterialExpressionInput& Input, float Default);

    private:
        Core::TMap<Uint32, FExpressionState> mStates{};
        Core::TMap<Core::FString, Uint32> mParameterNames{};
        FMaterialGraphProgram mProgram{};
        const FMaterialGraph& mGraph;
        Core::FString& mError;
        Uint32& mErrorExpression;
    };

    FMaterialGraphBuilder::FMaterialGraphBuilder(const FMaterialGraph& Graph, Core::FString& Error, Uint32& ErrorExpression)
        : mGraph{Graph},
          mError{Error},
          mErrorExpression{ErrorExpression} {
    }

    Uint32 FMaterialGraphBuilder::Fail(Uint32 Id, Core::FString Message) {
        if (mError.empty()) {
            mError = std::move(Message);
            mErrorExpression = Id;
        }

        return 0;
    }

    Uint32 FMaterialGraphBuilder::Append(const FMaterialGraphOperation& Operation) {
        mProgram.mOperations.push_back(Operation);

        return static_cast<Uint32>(mProgram.mOperations.size());
    }

    Uint32 FMaterialGraphBuilder::Width(Uint32 Operation) const {
        return mProgram.mOperations[Operation - 1].mWidth;
    }

    Uint32 FMaterialGraphBuilder::Resolve(const FMaterialExpressionInput& Input) {
        const auto Found{mStates.find(Input.mExpression)};

        if (Found == mStates.end()) {
            return Fail(FMaterialGraph::OutputId, "A connection references a missing expression.");
        }

        FExpressionState& State{Found->second};
        const FMaterialExpression& Expression{*State.mExpression};
        if (Expression.mType == EMaterialExpression::TextureObject) {
            return Fail(Expression.mId, "Texture Object outputs require a Tex input.");
        }

        const Uint32 OutputCount{Expression.mType == EMaterialExpression::TextureSample ? 6u : Expression.mType == EMaterialExpression::VectorParameter ? 3u : 1u};
        const Uint32 Output{Input.mOutput};

        if (Output == 0 || Output > OutputCount) {
            return Fail(Expression.mId, "The connection references an invalid output.");
        }

        const Uint32 Operation{Visit(State)};

        if (Operation == 0 || OutputCount == 1 || Output == 3) {
            return Operation;
        }

        if (State.mOutputs[Output - 1] == 0) {
            constexpr Core::TStaticArray<Uint32, 6> Masks{7, 8, 15, 1, 2, 4};
            State.mOutputs[Output - 1] = Append({EMaterialExpression::ComponentMask, Output == 1 ? 3u : 1u, Operation, 0, Masks[Output - 1], {}, Expression.mId});
        }

        return State.mOutputs[Output - 1];
    }

    Uint32 FMaterialGraphBuilder::Visit(FExpressionState& State) {
        if (State.mVisiting) {
            return Fail(State.mExpression->mId, "Material expressions cannot form a cycle.");
        }

        if (State.mOperation == 0) {
            State.mVisiting = true;
            State.mOperation = Emit(*State.mExpression);
            State.mVisiting = false;
        }

        return State.mOperation;
    }

    Uint32 FMaterialGraphBuilder::Emit(const FMaterialExpression& Expression) {
        const Uint32 Id{Expression.mId};
        const auto Type{Expression.mType};

        switch (Type) {
        case EMaterialExpression::Constant:
            return Append({Type, Expression.mComponents, 0, 0, 0, Expression.mValue, Id});
        case EMaterialExpression::ScalarParameter:
        case EMaterialExpression::VectorParameter: {
            if (!mParameterNames.emplace(Expression.mName, Id).second) {
                return Fail(Id, "Parameter names must be unique.");
            }

            const Uint32 Slot{static_cast<Uint32>(mProgram.mParameters.size())};
            mProgram.mParameters.push_back(Expression.mValue);

            return Append({Type, Type == EMaterialExpression::ScalarParameter ? 1u : 4u, 0, 0, Slot, {}, Id});
        }
        case EMaterialExpression::TextureCoordinate:
            return Append({Type, 2, 0, 0, 0, {}, Id});
        case EMaterialExpression::TextureSample: {
            const FMaterialExpression* TextureSource{mGraph.GetTextureSource(Expression)};
            if (TextureSource == nullptr) {
                return Fail(Id, "Tex requires a Texture Object output.");
            }

            const Uint32 UV{Expression.mInputs[0].mExpression != 0 ? Resolve(Expression.mInputs[0]) : Append({EMaterialExpression::TextureCoordinate, 2, 0, 0, 0, {}, Id})};

            if (UV == 0 || Width(UV) != 2) {
                return Fail(Id, "Texture Sample UV requires a float2.");
            }

            FMaterialGraphOperation Operation{Type, 4, UV, 0, 0, {}, Id};
            Operation.mMipMode = Expression.mMipMode;
            Operation.mSamplerSource = Expression.mSamplerSource;
            Operation.mSamplerType = TextureSource->mSamplerType;

            if (Expression.mMipMode == EMaterialMipMode::Level || Expression.mMipMode == EMaterialMipMode::Bias) {
                Operation.mB = Expression.mInputs[1].mExpression != 0 ? Resolve(Expression.mInputs[1]) : Append({EMaterialExpression::Constant, 1, 0, 0, 0, {Expression.mMipValue, 0.0f, 0.0f, 0.0f}, Id});
                if (Operation.mB == 0 || Width(Operation.mB) != 1) {
                    return Fail(Id, "Texture Sample mip input requires a scalar.");
                }
            } else if (Expression.mMipMode == EMaterialMipMode::Derivative) {
                const FMaterialExpressionInput& DDX{Expression.mInputs[2]};
                const FMaterialExpressionInput& DDY{Expression.mInputs[3]};
                Operation.mB = DDX.mExpression != 0 ? Resolve(DDX) : 0u;
                Operation.mC = DDY.mExpression != 0 ? Resolve(DDY) : 0u;

                if ((DDX.mExpression != 0 && (Operation.mB == 0 || Width(Operation.mB) != 2)) || (DDY.mExpression != 0 && (Operation.mC == 0 || Width(Operation.mC) != 2))) {
                    return Fail(Id, "Texture Sample derivatives require float2 values.");
                }
            }

            const auto Texture{std::ranges::find(mProgram.mTextures, TextureSource->mId, &FMaterialGraphTexture::mExpression)};
            Operation.mArgument = static_cast<Uint32>(Texture - mProgram.mTextures.begin());
            if (Texture == mProgram.mTextures.end()) {
                mProgram.mTextures.push_back({TextureSource->mTexture, TextureSource->mId, TextureSource->mSamplerType, TextureSource->mType == EMaterialExpression::TextureObject});
            }

            return Append(Operation);
        }
        case EMaterialExpression::Add:
        case EMaterialExpression::Multiply: {
            const float Default{Type == EMaterialExpression::Add ? 0.0f : 1.0f};
            const Uint32 A{Expression.mInputs[0].mExpression != 0 ? Resolve(Expression.mInputs[0]) : Append({EMaterialExpression::Constant, 1, 0, 0, 0, {Default, 0.0f, 0.0f, 0.0f}, Id})};
            const Uint32 B{Expression.mInputs[1].mExpression != 0 ? Resolve(Expression.mInputs[1]) : Append({EMaterialExpression::Constant, 1, 0, 0, 0, {Default, 0.0f, 0.0f, 0.0f}, Id})};

            if (A == 0 || B == 0 || (Width(A) != Width(B) && Width(A) != 1 && Width(B) != 1)) {
                return Fail(Id, "Arithmetic inputs require matching widths or a scalar.");
            }

            return Append({Type, std::max(Width(A), Width(B)), A, B, 0, {}, Id});
        }
        case EMaterialExpression::ComponentMask: {
            const Uint32 Value{Expression.mInputs[0].mExpression != 0 ? Resolve(Expression.mInputs[0]) : Append({EMaterialExpression::Constant, 4, 0, 0, 0, {}, Id})};

            if (Value == 0 || (Expression.mMask >> Width(Value)) != 0) {
                return Fail(Id, "The mask selects a channel outside the input.");
            }

            return Append({Type, static_cast<Uint32>(std::popcount(Expression.mMask)), Value, 0, Expression.mMask, {}, Id});
        }
        case EMaterialExpression::TextureObject:
            break;
        }

        return Fail(Id, "Unknown material expression.");
    }

    Uint32 FMaterialGraphBuilder::MaterialInput(const FMaterialExpressionInput& Input, float Default) {
        if (Input.mExpression == 0) {
            return Append({EMaterialExpression::Constant, 3, 0, 0, 0, {Default, Default, Default, 0.0f}, FMaterialGraph::OutputId});
        }

        const Uint32 Value{Resolve(Input)};

        if (Value == 0 || (Width(Value) != 1 && Width(Value) != 3)) {
            return Fail(FMaterialGraph::OutputId, "Material outputs require a float3 or a scalar.");
        }

        return Value;
    }

    bool FMaterialGraphBuilder::Build(FMaterialGraphProgram& Program) {
        const FMaterialGraph& Graph{mGraph};
        if (Graph.mExpressions.size() > FMaterialGraph::MaxExpressions || !std::isfinite(Graph.mOutputX) || !std::isfinite(Graph.mOutputY)) {
            Fail(FMaterialGraph::OutputId, "Invalid material graph size or output position.");

            return false;
        }

        for (const FMaterialExpression& Expression : Graph.mExpressions) {
            const auto Values{Expression.mValue.ToArray()};
            const bool Parameter{Expression.mType == EMaterialExpression::ScalarParameter || Expression.mType == EMaterialExpression::VectorParameter};
            const Uint32 InputMask{Expression.mType == EMaterialExpression::TextureSample ? (1u << FMaterialExpression::MaxInputs) - 1u : Expression.GetInputMask()};

            if (Expression.mId == 0 || Expression.mId > 0x7fffffffu || !mStates.emplace(Expression.mId, FExpressionState{&Expression}).second || Expression.mType > EMaterialExpression::TextureObject || Expression.mComponents < 1 || Expression.mComponents > 4 || Expression.mMask == 0 || Expression.mMask > 15 || !std::isfinite(Expression.mX) || !std::isfinite(Expression.mY) || !std::ranges::all_of(Values, [](float Value) {
                return std::isfinite(Value);
            }) || (Parameter && (Expression.mName.empty() || Expression.mName.size() > 64 || Expression.mName.find_first_of("\r\n") != Core::FString::npos || Expression.mName.find('\0') != Core::FString::npos)) || Expression.mMipMode > EMaterialMipMode::Derivative || Expression.mSamplerSource > EMaterialSamplerSource::Clamp || Expression.mSamplerType > EMaterialSamplerType::Normal || !std::isfinite(Expression.mMipValue)) {
                Fail(Expression.mId, "Invalid material expression properties.");

                return false;
            }

            for (Uint32 Index{}; Index < Expression.mInputs.size(); ++Index) {
                const FMaterialExpressionInput& Input{Expression.mInputs[Index]};

                if ((Input.mExpression == 0 && Input.mOutput != 0) || ((InputMask & (1u << Index)) == 0 && Input.mExpression != 0)) {
                    Fail(Expression.mId, "The expression contains an invalid input connection.");

                    return false;
                }
            }
        }

        if ((Graph.mBaseColor.mExpression == 0 && Graph.mBaseColor.mOutput != 0) || (Graph.mEmissive.mExpression == 0 && Graph.mEmissive.mOutput != 0)) {
            Fail(FMaterialGraph::OutputId, "The material contains an invalid output connection.");

            return false;
        }

        mProgram.mBaseColor = MaterialInput(Graph.mBaseColor, 1.0f);
        mProgram.mEmissive = MaterialInput(Graph.mEmissive, 0.0f);

        if (!mError.empty()) {
            return false;
        }

        if (mProgram.mTextures.size() > FMaterialGraph::MaxTextures || mProgram.mParameters.size() > FMaterialGraph::MaxParameters) {
            Fail(FMaterialGraph::OutputId, "The material exceeds the texture or parameter slot limit.");

            return false;
        }

        FMaterialGraphProgram Candidate{mProgram};

        for (const FMaterialExpression& Expression : Graph.mExpressions) {
            if (Expression.mType != EMaterialExpression::TextureObject && Visit(mStates.at(Expression.mId)) == 0) {
                return false;
            }
        }

        Candidate.mCodeKey = std::format("{}/{}:", Candidate.mBaseColor, Candidate.mEmissive);

        for (const FMaterialGraphOperation& Operation : Candidate.mOperations) {
            Candidate.mCodeKey += std::format("{}/{}/{}/{}/{}:", static_cast<Uint32>(Operation.mType), Operation.mWidth, Operation.mA, Operation.mB, Operation.mArgument);

            if (Operation.mType == EMaterialExpression::Constant) {
                const auto Values{Operation.mLiteral.ToArray()};

                for (Uint32 Index{}; Index < Operation.mWidth; ++Index) {
                    Candidate.mCodeKey += std::format("{:08x}", std::bit_cast<Uint32>(Values[Index]));
                }

                Candidate.mCodeKey += ':';
            } else if (Operation.mType == EMaterialExpression::TextureSample) {
                Candidate.mCodeKey += std::format("{}/{}/{}/{}:", Operation.mC, static_cast<Uint32>(Operation.mMipMode), static_cast<Uint32>(Operation.mSamplerSource), static_cast<Uint32>(Operation.mSamplerType));
            }
        }

        Program = std::move(Candidate);

        return true;
    }
}

Uint32 FMaterialExpression::GetInputMask() const {
    switch (mType) {
    case EMaterialExpression::TextureSample: {
        constexpr Uint32 TextureMask{1u << TextureInputIndex};
        if (mMipMode == EMaterialMipMode::Derivative) {
            return TextureMask | 0b1101u;
        }

        return TextureMask | (mMipMode == EMaterialMipMode::Automatic ? 0b0001u : 0b0011u);
    }
    case EMaterialExpression::Add:
    case EMaterialExpression::Multiply:
        return 0b0011u;
    case EMaterialExpression::ComponentMask:
        return 0b0001u;
    default:
        return 0u;
    }
}

bool FMaterialGraph::Build(FMaterialGraphProgram& Program, Core::FString& Error, Uint32& ErrorExpression) const {
    Error.clear();
    ErrorExpression = OutputId;
    FMaterialGraphBuilder Builder{*this, Error, ErrorExpression};

    return Builder.Build(Program);
}

const FMaterialExpression* FMaterialGraph::GetTextureSource(const FMaterialExpression& Expression) const {
    if (Expression.mType == EMaterialExpression::TextureObject) {
        return &Expression;
    }

    if (Expression.mType != EMaterialExpression::TextureSample) {
        return nullptr;
    }

    const FMaterialExpressionInput& Input{Expression.mInputs[FMaterialExpression::TextureInputIndex]};
    if (Input.mExpression == 0) {
        return &Expression;
    }

    const auto Source{std::ranges::find(mExpressions, Input.mExpression, &FMaterialExpression::mId)};
    return Source != mExpressions.end() && Source->mType == EMaterialExpression::TextureObject && Input.mOutput == 1 ? &*Source : nullptr;
}
