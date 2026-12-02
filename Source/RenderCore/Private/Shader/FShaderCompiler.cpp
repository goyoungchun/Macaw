/**
 * @file FShaderCompiler.cpp
 * @brief HLSL 컴파일과 진단 및 include 의존성 수집에 대한 구현입니다.
 * @ingroup RenderCore
 */

#include "RenderCore/Shader/FShaderCompiler.h"
#include "Core/FilePath.h"
#include "FShaderIncludeHandler.h"
#include "FShaderFile.h"

#include <wrl/client.h>

#include <cctype>
#include <regex>
#include <utility>

using namespace RenderCore;

namespace {
    bool IsIdentifierCharacter(char Character) {
        return std::isalnum(static_cast<unsigned char>(Character)) != 0 || Character == '_';
    }

    Index_t SkipSpaces(std::string_view Source, Index_t Position) {
        while (Position < Source.size() && std::isspace(static_cast<unsigned char>(Source[Position])) != 0) {
            ++Position;
        }

        return Position;
    }

    // 전처리로 매크로와 include를 펼친 뒤 실제 진입 함수에만 커버리지 검사를 넣습니다.
    bool InsertPixelCoverage(Core::FString& Source, std::string_view EntryPoint) {
        const std::string_view Code{Source};

        for (Index_t Name{Code.find(EntryPoint)}; Name != Code.npos; Name = Code.find(EntryPoint, Name + EntryPoint.size())) {
            const Index_t Open{SkipSpaces(Code, Name + EntryPoint.size())};
            if ((Name != 0 && IsIdentifierCharacter(Code[Name - 1])) || Open == Code.size() || Code[Open] != '(') {
                continue;
            }

            Index_t Close{Open + 1};
            for (Index_t Depth{1}; Close < Code.size(); ++Close) {
                if (Code[Close] == '(') {
                    ++Depth;
                } else if (Code[Close] == ')' && --Depth == 0) {
                    break;
                }
            }

            if (Close == Code.size()) {
                continue;
            }

            Index_t Body{SkipSpaces(Code, Close + 1)};
            if (Body < Code.size() && Code[Body] == ':') {
                Body = SkipSpaces(Code, Body + 1);
                while (Body < Code.size() && IsIdentifierCharacter(Code[Body])) {
                    ++Body;
                }
                Body = SkipSpaces(Code, Body);
            }

            if (Body == Code.size() || Code[Body] != '{') {
                continue;
            }

            constexpr std::string_view CoverageInput{"float2 MacawCoveragePosition : TEXCOORD15"};
            const Index_t First{SkipSpaces(Code, Open + 1)};
            const bool VoidParameter{Code.substr(First, 4) == "void" && SkipSpaces(Code, First + 4) == Close};
            // FXC는 정점에서 전달하는 입력이 시스템에서 생성하는 픽셀 입력보다 앞에 있어야 합니다.
            static const std::regex SystemGeneratedInput{
                R"((^|,)[^,:]*:\s*SV_(IsFrontFace|PrimitiveID|SampleIndex|Coverage|InnerCoverage)\b)",
                std::regex::icase,
            };
            const auto Parameters{Code.substr(First, Close - First)};
            std::match_results<std::string_view::const_iterator> SystemInput{};
            const Index_t InsertAt{
                std::regex_search(Parameters.begin(), Parameters.end(), SystemInput, SystemGeneratedInput)
                    ? First + static_cast<Index_t>(SystemInput.position()) : Close,
            };
            Source.insert(Body + 1, " ApplyMacawPixelCoverage(MacawCoveragePosition); ");

            if (VoidParameter) {
                Source.replace(First, 4, CoverageInput);
            } else if (InsertAt == First) {
                Source.insert(InsertAt, Core::FString{CoverageInput} + (First == Close ? "" : ", "));
            } else {
                Source.insert(InsertAt, ", " + Core::FString{CoverageInput});
            }

            // 홀 픽셀은 깊이와 스텐실도 기록하지 않아야 합니다.
            static const std::regex EarlyDepthStencil{R"(\[\s*earlydepthstencil\s*\])", std::regex::icase};
            for (std::sregex_iterator Match{Source.begin(), Source.end(), EarlyDepthStencil}, End{}; Match != End; ++Match) {
                const Index_t Start{static_cast<Index_t>(Match->position())};
                const Index_t EndPosition{Start + static_cast<Index_t>(Match->length())};
                for (Index_t Index{Start}; Index < EndPosition; ++Index) {
                    if (Source[Index] != '\n' && Source[Index] != '\r') {
                        Source[Index] = ' ';
                    }
                }
            }

            return true;
        }

        return false;
    }

    void ReadDiagnostics(ID3DBlob* Errors, Core::FString& Diagnostics) {
        if (Errors == nullptr) {
            return;
        }

        Diagnostics.append(static_cast<const char*>(Errors->GetBufferPointer()), Errors->GetBufferSize());
        while (!Diagnostics.empty() && Diagnostics.back() == '\0') {
            Diagnostics.pop_back();
        }
    }

    bool CompileSource(const FShaderDescription& Description, const std::filesystem::path& EditedPath, std::string_view EditedSource, FShaderCompilation* Compilation, Core::FString& Diagnostics) {
        FShaderDescription Normalized{Description};
        if (!Normalized.Normalize(Diagnostics)) {
            return false;
        }

        std::filesystem::path OverridePath{};
        if (!EditedPath.empty() && !ShaderFile::NormalizePath(EditedPath, OverridePath, Diagnostics)) {
            return false;
        }

        Core::TArray<Uint8> DiskSource{};
        FShaderDependency RootDependency{};
        std::string_view Source{EditedSource};
        if (!OverridePath.empty() && Core::FilePath::ToLower(Normalized.mSourcePath) == Core::FilePath::ToLower(OverridePath)) {
            RootDependency.mPath = Normalized.mSourcePath;
        } else if (!Normalized.mGeneratedSource.empty()) {
            if (!ShaderFile::Inspect(Normalized.mSourcePath, RootDependency)) {
                Diagnostics = "Cannot inspect generated shader source: " + Core::FilePath::ToGenericUtf8(Normalized.mSourcePath);

                return false;
            }

            Source = Normalized.mGeneratedSource;
        } else {
            if (!ShaderFile::Read(Normalized.mSourcePath, DiskSource, RootDependency, Diagnostics)) {
                return false;
            }

            Source = {reinterpret_cast<const char*>(DiskSource.data()), DiskSource.size()};
        }

        if (Source.empty()) {
            Diagnostics = "Shader source is empty: " + Core::FilePath::ToGenericUtf8(Normalized.mSourcePath);

            return false;
        }

        Core::TArray<D3D_SHADER_MACRO> Macros{};
        Macros.reserve(Normalized.mMacros.size() + 1);

        for (const RenderCore::FShaderMacro& Macro : Normalized.mMacros) {
            Macros.push_back({Macro.mName.c_str(), Macro.mValue.c_str()});
        }

        Macros.push_back({nullptr, nullptr});

        const Core::FString SourceName{Core::FilePath::ToGenericUtf8(Normalized.mSourcePath)};
        Core::FString SourceWithCoverage{};
        const bool HasCoverage{!Normalized.mPixelCoverageInclude.empty()};

        if (HasCoverage) {
            if (Source.starts_with("\xef\xbb\xbf")) {
                Source.remove_prefix(3);
            }

            SourceWithCoverage = "#include \"" + Core::FilePath::ToGenericUtf8(Normalized.mPixelCoverageInclude) + "\"\n#line 1\n";
            SourceWithCoverage.append(Source);
            Source = SourceWithCoverage;
        }

        FShaderIncludeHandler Includes{Normalized, Source.data(), RootDependency, OverridePath, EditedSource};
        Core::FString PreprocessedSource{};
        Microsoft::WRL::ComPtr<ID3DBlob> Code{};
        Microsoft::WRL::ComPtr<ID3DBlob> Errors{};

        if (HasCoverage) {
            Microsoft::WRL::ComPtr<ID3DBlob> Preprocessed{};
            const HRESULT Result{D3DPreprocess(Source.data(), Source.size(), SourceName.c_str(), Macros.data(), &Includes, Preprocessed.GetAddressOf(), Errors.GetAddressOf())};
            ReadDiagnostics(Errors.Get(), Diagnostics);
            Errors.Reset();

            if (FAILED(Result) || Preprocessed == nullptr) {
                Diagnostics += "\nCannot preprocess pixel coverage: " + SourceName + "\n" + Includes.GetDiagnostics();
                return false;
            }

            PreprocessedSource.assign(static_cast<const char*>(Preprocessed->GetBufferPointer()), Preprocessed->GetBufferSize());
            if (!PreprocessedSource.empty() && PreprocessedSource.back() == '\0') {
                PreprocessedSource.pop_back();
            }

            if (!InsertPixelCoverage(PreprocessedSource, Normalized.mEntryPoint)) {
                Diagnostics += "\nCannot insert pixel coverage into entry point: " + Normalized.mEntryPoint;
                return false;
            }

            Source = PreprocessedSource;
        }

        const HRESULT Result{D3DCompile(Source.data(), Source.size(), SourceName.c_str(), HasCoverage ? nullptr : Macros.data(), HasCoverage ? nullptr : &Includes, Normalized.mEntryPoint.c_str(), Normalized.mTargetProfile.c_str(), Normalized.mCompileFlags, 0, Code.GetAddressOf(), Errors.GetAddressOf())};
        ReadDiagnostics(Errors.Get(), Diagnostics);

        if (FAILED(Result) || Code == nullptr) {
            if (!Includes.GetDiagnostics().empty()) {
                Diagnostics += "\n" + Includes.GetDiagnostics();
            }

            if (Diagnostics.empty()) {
                Diagnostics = "D3DCompile failed: " + SourceName;
            }

            return false;
        }

        if (Compilation == nullptr) {
            return true;
        }

        const auto BuildTime{std::filesystem::file_time_type::clock::now()};

        if (!RenderCore::ShaderFile::IsSnapshotCurrent(Includes.GetDependencies())) {
            Diagnostics = "Shader dependencies changed during compilation; retry the request: " + SourceName;

            return false;
        }

        RenderCore::FShaderCompilation Candidate{};
        const auto* Begin{static_cast<const Uint8*>(Code->GetBufferPointer())};

        Candidate.mByteCode.assign(Begin, Begin + Code->GetBufferSize());
        Candidate.mDependencies = Includes.GetDependencies();
        Candidate.mBuildTime = BuildTime;
        *Compilation = std::move(Candidate);

        return true;
    }
}

/**
 * @brief 정규화한 설명으로 HLSL을 컴파일하고 바이트코드와 의존성을 수집합니다.
 */
bool FShaderCompiler::Compile(const FShaderDescription& Description, FShaderCompilation& Compilation, Core::FString& Diagnostics) const {
    return CompileSource(Description, {}, {}, &Compilation, Diagnostics);
}

bool FShaderCompiler::ValidateSource(const FShaderDescription& Description, const std::filesystem::path& EditedPath, std::string_view EditedSource, Core::FString& Diagnostics) const {
    return CompileSource(Description, EditedPath, EditedSource, nullptr, Diagnostics);
}
