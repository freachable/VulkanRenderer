// p1_010 (GitHub #14)
// Frustum culling of terrain chunks and buildings on the GPU. Every visible item appends one indirect
// draw command; the counters are the draw counts of vkCmdDraw(Indexed)IndirectCount.
// Same rules as the CPU path: Frustum::intersectsAabb and selectTerrainLodLevel (p1_009, p1_014).

static const uint lodLevels = 4;  // terrainLodLevels

// Mirrors CullParams in src/map/culling/GpuCulling.cpp.
struct CullParams
{
    float4 planes[6];       // Inward-facing: inside when dot(xyz, p) + w >= 0.
    float3 cameraPosition;
    uint   itemCount;
    uint   useLod;          // 0: terrain always at level 0.
};

struct TerrainItem
{
    float4 boundsMin;
    float4 boundsMax;
    uint2  levels[lodLevels];  // x = first index, y = index count
};

struct BuildingItem
{
    float4 boundsMin;
    float4 boundsMax;
    uint   firstVertex;
    uint   vertexCount;
    uint2  padding;
};

// VkDrawIndexedIndirectCommand
struct DrawIndexedCommand
{
    uint indexCount;
    uint instanceCount;
    uint firstIndex;
    int  vertexOffset;
    uint firstInstance;
};

// VkDrawIndirectCommand
struct DrawCommand
{
    uint vertexCount;
    uint instanceCount;
    uint firstVertex;
    uint firstInstance;
};

// Positions in counts, see GpuCullCounts.
static const uint terrainDraws   = 0;
static const uint buildingDraws  = 1;
static const uint terrainIndices = 2;
static const uint levelDraws     = 4;  // 4 .. 7: chunks drawn at each level

[[vk::push_constant]] ConstantBuffer<CullParams> params;

[[vk::binding(0, 0)]] StructuredBuffer<TerrainItem>          terrainItems;
[[vk::binding(1, 0)]] RWStructuredBuffer<DrawIndexedCommand> terrainCommands;
[[vk::binding(2, 0)]] StructuredBuffer<BuildingItem>         buildingItems;
[[vk::binding(3, 0)]] RWStructuredBuffer<DrawCommand>        buildingCommands;
[[vk::binding(4, 0)]] RWStructuredBuffer<uint>               counts;

bool isVisible(float3 boundsMin, float3 boundsMax)
{
    for (int i = 0; i < 6; i++)
    {
        float4 plane = params.planes[i];

        // The box corner furthest along the plane normal.
        float3 corner = float3(plane.x >= 0.0 ? boundsMax.x : boundsMin.x,
                               plane.y >= 0.0 ? boundsMax.y : boundsMin.y,
                               plane.z >= 0.0 ? boundsMax.z : boundsMin.z);

        if (dot(plane.xyz, corner) + plane.w < 0.0)
            return false;
    }
    return true;
}

uint selectLodLevel(float3 boundsMin, float3 boundsMax)
{
    float3 closest = clamp(params.cameraPosition, boundsMin, boundsMax);
    float  dist    = length(params.cameraPosition - closest);
    float  limit   = 2.0 * max(boundsMax.x - boundsMin.x, boundsMax.y - boundsMin.y);

    uint level = 0;
    while (level < lodLevels - 1 && limit > 0.0 && dist >= limit)
    {
        level++;
        limit *= 2.0;
    }
    return level;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void terrainMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= params.itemCount)
        return;

    TerrainItem item = terrainItems[id.x];
    if (!isVisible(item.boundsMin.xyz, item.boundsMax.xyz))
        return;

    uint  level = params.useLod != 0 ? selectLodLevel(item.boundsMin.xyz, item.boundsMax.xyz) : 0;
    uint2 range = item.levels[level];

    uint slot;
    InterlockedAdd(counts[terrainDraws], 1, slot);
    InterlockedAdd(counts[terrainIndices], range.y);
    InterlockedAdd(counts[levelDraws + level], 1);

    DrawIndexedCommand command;
    command.indexCount    = range.y;
    command.instanceCount = 1;
    command.firstIndex    = range.x;
    command.vertexOffset  = 0;
    command.firstInstance = 0;
    terrainCommands[slot] = command;
}

[shader("compute")]
[numthreads(64, 1, 1)]
void buildingMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= params.itemCount)
        return;

    BuildingItem item = buildingItems[id.x];
    if (!isVisible(item.boundsMin.xyz, item.boundsMax.xyz))
        return;

    uint slot;
    InterlockedAdd(counts[buildingDraws], 1, slot);

    DrawCommand command;
    command.vertexCount   = item.vertexCount;
    command.instanceCount = 1;
    command.firstVertex   = item.firstVertex;
    command.firstInstance = 0;
    buildingCommands[slot] = command;
}
