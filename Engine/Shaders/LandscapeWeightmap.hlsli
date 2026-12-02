#ifndef MacawLandscapeWeightmapIncluded
#define MacawLandscapeWeightmapIncluded

// Renderer의 FLandscapeWeightmapConstants와 같은 순서로 배치합니다.
cbuffer LandscapeWeightmapConstants : register(b8) {
    uint4 LandscapeChannelsByMaterialLayer;
    float2 LandscapeInverseWeightmapSize;
    uint LandscapeWeightmapEnabled;
    uint LandscapeWeightmapPadding;
    float4 LandscapeLayerTilesPerMeter;
};

float2 GetLandscapeLayerTilingUV(float2 WorldXY, uint LayerIndex) {
    return WorldXY * LandscapeLayerTilesPerMeter[LayerIndex];
}

#endif
