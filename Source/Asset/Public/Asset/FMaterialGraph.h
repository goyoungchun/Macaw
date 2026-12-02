#pragma once

#include "Core/Guid.h"
#include "Core/Math/FVector4.h"
#include "Core/Types.h"

namespace Asset {
    enum class EMaterialExpression : Uint32 {
        Constant,
        ScalarParameter,
        VectorParameter,
        TextureCoordinate,
        TextureSample,
        Add,
        Multiply,
        ComponentMask
    };

    struct FMaterialExpressionInput {
        Uint32 mExpression{};
        Uint32 mOutput{};
    };

    struct FMaterialExpression {
        Uint32 mId{};
        Asset::EMaterialExpression mType{};
        Core::TStaticArray<Asset::FMaterialExpressionInput, 2> mInputs{};
        FVector4 mValue{1.0f, 1.0f, 1.0f, 1.0f};
        Uint32 mComponents{1};
        Uint32 mMask{1};
        Core::FString mName{};
        Core::FGuid mTexture{Core::FGuid::Null()};
        float mX{};
        float mY{};
    };

    struct FMaterialGraphOperation {
        Asset::EMaterialExpression mType{};
        Uint32 mWidth{};
        Uint32 mA{};
        Uint32 mB{};
        Uint32 mArgument{};
        FVector4 mLiteral{};
        Uint32 mExpression{};
    };

    struct FMaterialGraphProgram {
        Core::TArray<Asset::FMaterialGraphOperation> mOperations{};
        Core::TArray<FVector4> mParameters{};
        Core::TArray<Core::FGuid> mTextures{};
        Core::TArray<Uint32> mTextureExpressions{};
        Core::FString mCodeKey{};
        Uint32 mBaseColor{};
        Uint32 mEmissive{};
    };

    struct FMaterialGraph {
        static constexpr Uint32 OutputId{0};
        static constexpr Uint32 MaxExpressions{128};
        static constexpr Uint32 MaxParameters{16};
        static constexpr Uint32 MaxTextures{8};
        static constexpr Uint32 ParameterSlot{7};
        static constexpr Uint32 TextureSlot{24};

        bool Build(Asset::FMaterialGraphProgram& Program, Core::FString& Error, Uint32& ErrorExpression) const;

        Core::TArray<Asset::FMaterialExpression> mExpressions{};
        Asset::FMaterialExpressionInput mBaseColor{};
        Asset::FMaterialExpressionInput mEmissive{};
        float mOutputX{450.0f};
        float mOutputY{100.0f};
        bool mTwoSided{};
    };
}
