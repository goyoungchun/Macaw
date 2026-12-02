#ifndef MacawLandscapeSplatIncluded
#define MacawLandscapeSplatIncluded

#include "LandscapeWeightmap.hlsli"

Texture2D<float4> LandscapeWeightmap : register(t32);
Texture2D<float4> LandscapeAlbedo[4] : register(t33);
Texture2D<float4> LandscapeNormal[4] : register(t37);
SamplerState LandscapeWeightmapSampler : register(s2);
SamplerState LandscapeLayerSampler : register(s11);

void EvaluateLandscapeSplat(FPixelInput Input, out float3 Albedo, out float3 NormalWS) {
    const float4 RawWeights = LandscapeWeightmap.Sample(LandscapeWeightmapSampler, Input.mWeightmapUV);
    const float WeightSum = dot(RawWeights, float4(1, 1, 1, 1));

    // 비어 있는 영역은 원본 R 채널에 연결된 레이어로 채웁니다.
    const float4 WeightsByChannel = WeightSum > 1e-5f ? RawWeights / WeightSum : float4(1, 0, 0, 0);
    const uint4 Channels = LandscapeChannelsByMaterialLayer;
    const float4 Weights = float4(WeightsByChannel[Channels.x], WeightsByChannel[Channels.y], WeightsByChannel[Channels.z], WeightsByChannel[Channels.w]);

    const float2 LayerUV0 = GetLandscapeLayerTilingUV(Input.mWorldPosition.xy, 0);
    const float2 LayerUV1 = GetLandscapeLayerTilingUV(Input.mWorldPosition.xy, 1);
    const float2 LayerUV2 = GetLandscapeLayerTilingUV(Input.mWorldPosition.xy, 2);
    const float2 LayerUV3 = GetLandscapeLayerTilingUV(Input.mWorldPosition.xy, 3);

    Albedo = Weights.x * LandscapeAlbedo[0].Sample(LandscapeLayerSampler, LayerUV0).rgb
           + Weights.y * LandscapeAlbedo[1].Sample(LandscapeLayerSampler, LayerUV1).rgb
           + Weights.z * LandscapeAlbedo[2].Sample(LandscapeLayerSampler, LayerUV2).rgb
           + Weights.w * LandscapeAlbedo[3].Sample(LandscapeLayerSampler, LayerUV3).rgb;

    // 가중치 합이 1이므로 선형 RGB를 가중합한 뒤 한 번만 디코딩합니다.
    const float3 MixedRGB = Weights.x * LandscapeNormal[0].Sample(LandscapeLayerSampler, LayerUV0).xyz
                          + Weights.y * LandscapeNormal[1].Sample(LandscapeLayerSampler, LayerUV1).xyz
                          + Weights.z * LandscapeNormal[2].Sample(LandscapeLayerSampler, LayerUV2).xyz
                          + Weights.w * LandscapeNormal[3].Sample(LandscapeLayerSampler, LayerUV3).xyz;
    const float3 MixedNormal = MixedRGB * 2.0f - 1.0f;
    const float3 NormalTS = dot(MixedNormal, MixedNormal) > 1e-8f
        ? normalize(MixedNormal) : float3(0, 0, 1);

    // 월드 XY 투영의 U축을 표면에 맞추고, 수직면에서는 메시 접선을 사용합니다.
    const float3 GeometryNormal = SafeNormal(Input.mNormal);
    const float Handedness = GeometryNormal.z < 0.0f ? -1.0f : 1.0f;
    const float3 Tangent = cross(float3(0, 1, 0), GeometryNormal) * Handedness;
    const float4 TilingTangent = abs(GeometryNormal.z) > 1e-4f ? float4(Tangent, Handedness) : Input.mTangent;
    NormalWS = MappedNormal(GeometryNormal, TilingTangent, NormalTS * 0.5f + 0.5f);
}

#endif
