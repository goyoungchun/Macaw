#include "LandscapeVertex.hlsli"
#include "LandscapeHoleMask.hlsli"
#include "ViewConstants.hlsli"

cbuffer ObjectConstants : register(b0) {
    row_major float4x4 World;
};

struct FLandscapeDepthVertex {
    float4 mPosition : SV_POSITION;
    float2 mQuadPosition : TEXCOORD15;
};

FLandscapeDepthVertex VertexMain(float3 Position : POSITION) {
    // 표면 패스와 같은 월드 위치와 투영 경로를 사용합니다.
    Position = ApplyLandscapeGeometry(Position);
    const float3 WorldPosition = mul(float4(Position, 1.0f), World).xyz;

    FLandscapeDepthVertex Output;
    Output.mPosition = mul(float4(WorldPosition, 1.0f), ViewProjection);
    Output.mQuadPosition = Position.xy * LandscapeHeightmapOriginAndQuadsPerMeter.z;
    return Output;
}

void PixelMain(FLandscapeDepthVertex Input) {
    ApplyMacawPixelCoverage(Input.mQuadPosition);
}

static const float3 LandscapeLodColors[10] = {
    float3(0.35f, 0.75f, 0.95f),
    float3(0.35f, 0.85f, 0.55f),
    float3(0.90f, 0.80f, 0.30f),
    float3(0.95f, 0.50f, 0.30f),
    float3(0.85f, 0.40f, 0.70f),
    float3(0.55f, 0.45f, 0.90f),
    float3(0.20f, 0.30f, 0.95f),
    float3(0.15f, 0.65f, 0.60f),
    float3(0.95f, 0.25f, 0.25f),
    float3(0.90f, 0.90f, 0.90f),
};

float4 LodColorPixelMain(FLandscapeDepthVertex Input) : SV_TARGET {
#if defined(MacawLandscapeHoles)
    ApplyMacawPixelCoverage(Input.mQuadPosition);
#endif

    const uint ColorIndex = min(LandscapeDrawLod, 9u);
    return float4(LandscapeLodColors[ColorIndex], 0.45f);
}

float4 WireframePixelMain(FLandscapeDepthVertex Input) : SV_TARGET {
#if defined(MacawLandscapeHoles)
    ApplyMacawPixelCoverage(Input.mQuadPosition);
#endif

    return float4(0.025f, 0.025f, 0.025f, 0.85f);
}
