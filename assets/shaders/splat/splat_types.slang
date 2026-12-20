// Mirrors src/splat/SplatTypes.hpp (std430 layout).

struct Gaussian
{
    float3 center;     // 0..12
    float  pad0;       // 12..16
    float4 rotation;   // 16..32 (unit quaternion: x, y, z, w)
    float3 scale;      // 32..44 (pre-activated exp scale)
    float  opacity;    // 44..48 (pre-activated sigmoid opacity)
    float3 f_dc;       // 48..60 (SH band 0)
    float  pad1;       // 60..64
    float  f_rest[45]; // 64..244 (SH bands 1-3: 15 coeffs * 3 channels)
    float  pad2[3];    // 244..256
};

struct ProjectedSplat2D
{
    float4 ndcCenterDepth; // xy = NDC center [-1, 1], z = NDC depth [0, 1], w = positive view depth
    float4 axes;           // xy = 3-sigma major axis (NDC), zw = 3-sigma minor axis (NDC)
    float4 conicOpacity;   // xyz = inverse 2D covariance (a, b, c), w = opacity
    float4 color;          // rgb = evaluated SH color, w = unused
};

struct DrawIndirectCommand
{
    uint vertexCount;
    uint instanceCount;
    uint firstVertex;
    uint firstInstance;
};

struct SplatComputePushConstants
{
    uint numGaussians;
};
