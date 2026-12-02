#pragma once

#include "Asset/FMaterialGraph.h"

namespace Renderer::MaterialGraphShader {
    Core::FString Generate(const Asset::FMaterialGraphProgram& Program);
    Uint32 FindErrorExpression(const Asset::FMaterialGraphProgram& Program, const Core::FString& Diagnostics);
}
