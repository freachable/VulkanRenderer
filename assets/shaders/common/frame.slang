// Mirrors FrameUniforms in src/graphics/renderer/FrameUniforms.hpp.
struct FrameUniforms
{
    float4x4 view;
    float4x4 proj;
    float4x4 viewProj;
    float4   cameraPos;
    float4   viewport;
    float4   sunDirection;
};

[[vk::binding(0, 0)]] ConstantBuffer<FrameUniforms> frame;
