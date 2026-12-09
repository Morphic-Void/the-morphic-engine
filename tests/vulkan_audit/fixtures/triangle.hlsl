// Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
// License: MIT (see LICENSE file in repository root)

struct TriangleVertex
{
    float4 position : SV_Position;
    [[vk::location(0)]] float value : TEXCOORD0;
};

TriangleVertex triangle_vs(const uint id : SV_VertexID)
{
    const float4 positions[3] = {
        float4(-0.6, -0.5, 0.5, 1.0),
        float4(0.6, -0.5, 0.5, 1.0),
        float4(0.0, 0.5, 0.5, 1.0)
    };
    const float values[3] = { 0.0, 0.5, 1.0 };
    TriangleVertex result;
    result.position = positions[id];
    result.value = values[id];
    return result;
}

[[vk::location(0)]] float4 triangle_ps([[vk::location(0)]] const float value : TEXCOORD0) : SV_Target0
{
    return float4(value, (1.0 - value), 0.25, 1.0);
}
