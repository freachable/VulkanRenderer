#include "common/frame.slang"
#include "splat/splat_types.slang"

[[vk::push_constant]]
ConstantBuffer<SplatComputePushConstants> pc;

[[vk::binding(0, 1)]] StructuredBuffer<Gaussian>            inputGaussians;
[[vk::binding(1, 1)]] RWStructuredBuffer<ProjectedSplat2D>  projectedSplats;
[[vk::binding(2, 1)]] RWStructuredBuffer<DrawIndirectCommand> drawIndirectCmd;
[[vk::binding(3, 1)]] RWStructuredBuffer<uint>              sortKeys;
[[vk::binding(4, 1)]] RWStructuredBuffer<uint>              sortValues;

[shader("compute")]
[numthreads(256, 1, 1)]
void computeMain(uint3 tid : SV_DispatchThreadID)
{
    // Step 3 will implement culling, SH0-3, EWA Method 2 projection, and atomic compaction here.
    if (tid.x >= pc.numGaussians)
    {
        return;
    }
}
