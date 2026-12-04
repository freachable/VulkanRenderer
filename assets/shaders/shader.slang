#include "common/frame.slang"

struct VSInput {
    float3 inPosition;
    float3 inColor;
    float2 inTexCoord;
};

struct VSOutput
{
    float4 pos : SV_Position;
    float3 color;
    float2 texCoord;
};

[shader("vertex")]
VSOutput vertMain(VSInput input) 
{
    VSOutput output;
    output.pos = mul(frame.viewProj, float4(input.inPosition, 1.0));
    output.color = input.inColor;
    output.texCoord = input.inTexCoord;
    return output;
}

[[vk::binding(0, 1)]] Sampler2D texture;

[shader("fragment")]
float4 fragMain(VSOutput vertIn) : SV_TARGET 
{
    return texture.Sample(vertIn.texCoord);
    //return texture.Sample(vertIn.texCoord);
}
