#include "common/frame.slang"
#include "splat/splat_types.slang"

[[vk::binding(0, 1)]] StructuredBuffer<ProjectedSplat2D> projectedSplats;
[[vk::binding(1, 1)]] StructuredBuffer<uint>           sortedIndices;

struct VSOutput
{
    float4 pos          : SV_Position;
    float2 pixelOffset  : TEXCOORD0;
    nointerpolation float4 conicOpacity : TEXCOORD1;
    nointerpolation float3 color        : TEXCOORD2;
};

static const float2 kQuadCorners[6] = {
    float2(-1.0, -1.0),
    float2( 1.0, -1.0),
    float2( 1.0,  1.0),
    float2(-1.0, -1.0),
    float2( 1.0,  1.0),
    float2(-1.0,  1.0)
};

[shader("vertex")]
VSOutput vertMain(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    uint splatIdx = sortedIndices[instanceId];
    ProjectedSplat2D splat = projectedSplats[splatIdx];

    float2 corner = kQuadCorners[vertexId];
    float2 ndcOffset = corner.x * splat.axes.xy + corner.y * splat.axes.zw;

    VSOutput output;
    output.pos          = float4(splat.ndcCenterDepth.xy + ndcOffset, splat.ndcCenterDepth.z, 1.0);
    // Use ndcOffset directly so pixelOffset matches project.slang's conic basis regardless of viewport Y-flip.
    output.pixelOffset  = ndcOffset * (0.5 * frame.viewport.xy);
    output.conicOpacity = splat.conicOpacity;
    output.color        = splat.color.rgb;
    return output;
}

float3 srgbToLinear(float3 srgb)
{
    float3 clamped = max(srgb, float3(0.0, 0.0, 0.0));
    float3 lo = clamped / 12.92;
    float3 hi = pow((clamped + 0.055) / 1.055, 2.4);
    return select(clamped <= 0.04045, lo, hi);
}

[shader("fragment")]
float4 fragMain(VSOutput input) : SV_TARGET
{
    float2 d = input.pixelOffset;
    float3 conic = input.conicOpacity.xyz;

    float power = -0.5 * (conic.x * d.x * d.x + 2.0 * conic.y * d.x * d.y + conic.z * d.y * d.y);
    if (power > 0.0)
    {
        discard;
    }

    float alpha = min(0.99, input.conicOpacity.w * exp(power));
    if (alpha < (1.0 / 255.0))
    {
        discard;
    }

    float3 linearColor = srgbToLinear(input.color);
    return float4(linearColor * alpha, alpha);
}
