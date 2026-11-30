#ifndef MACAW_LANDSCAPE_HEIGHT_INCLUDED
#define MACAW_LANDSCAPE_HEIGHT_INCLUDED

Texture2D<float> LandscapeHeightMap : register(t13);

cbuffer LandscapeConstants : register(b6) {
    float LandscapeHeightRange;
    float LandscapeCellSize;
};

int2 LandscapeGridPoint(float2 LocalPosition, float4 GridUVTransform) {
    // Recover integer grid coordinates so neighboring chunks sample identical heights at their edges.
    return int2(round(LocalPosition / LandscapeCellSize + GridUVTransform.zw / GridUVTransform.xy));
}

int2 LandscapeLastTexel() {
    uint Width, Height;
    LandscapeHeightMap.GetDimensions(Width, Height);
    return int2(Width - 1, Height - 1);
}

float SampleLandscapeHeight(int2 GridPoint, float2 UVScale, int2 LastTexel) {
    const float2 Source = saturate(float2(GridPoint) * UVScale) * LastTexel;
    const int2 First = int2(Source);
    const int2 Next = min(First + 1, LastTexel);
    const float2 Weight = Source - First;
    const float Top = lerp(LandscapeHeightMap.Load(int3(First, 0)), LandscapeHeightMap.Load(int3(Next.x, First.y, 0)), Weight.x);
    const float Bottom = lerp(LandscapeHeightMap.Load(int3(First.x, Next.y, 0)), LandscapeHeightMap.Load(int3(Next, 0)), Weight.x);
    return lerp(Top, Bottom, Weight.y) * LandscapeHeightRange;
}

float3 LandscapeEdge(int2 GridPoint, int2 Offset, float CenterHeight, float2 UVScale, int2 LastTexel) {
    return float3(float2(Offset) * LandscapeCellSize, SampleLandscapeHeight(GridPoint + Offset, UVScale, LastTexel) - CenterHeight);
}

float3 LandscapeNormal(int2 GridPoint, float CenterHeight, float2 UVScale, int2 LastTexel) {
    const int2 LastPoint = int2(round(rcp(UVScale)));
    const float3 E = LandscapeEdge(GridPoint, int2(1, 0), CenterHeight, UVScale, LastTexel);
    const float3 N = LandscapeEdge(GridPoint, int2(0, 1), CenterHeight, UVScale, LastTexel);
    const float3 W = LandscapeEdge(GridPoint, int2(-1, 0), CenterHeight, UVScale, LastTexel);
    const float3 S = LandscapeEdge(GridPoint, int2(0, -1), CenterHeight, UVScale, LastTexel);
    const float3 NE = LandscapeEdge(GridPoint, int2(1, 1), CenterHeight, UVScale, LastTexel);
    const float3 SW = LandscapeEdge(GridPoint, int2(-1, -1), CenterHeight, UVScale, LastTexel);
    float3 Normal = float3(0.0f, 0.0f, 0.0f);

    // Include all incident triangles with the same diagonal as the CPU grid.
    if (GridPoint.x < LastPoint.x && GridPoint.y < LastPoint.y) {
        Normal += cross(E, NE) + cross(NE, N);
    }
    if (GridPoint.x > 0 && GridPoint.y > 0) {
        Normal += cross(SW, S) + cross(W, SW);
    }
    if (GridPoint.x > 0 && GridPoint.y < LastPoint.y) {
        Normal += cross(N, W);
    }
    if (GridPoint.x < LastPoint.x && GridPoint.y > 0) {
        Normal += cross(S, E);
    }

    return normalize(Normal);
}

#endif
