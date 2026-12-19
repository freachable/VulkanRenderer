#include "common/frame.slang"
#include "splat/splat_types.slang"

[[vk::push_constant]]
ConstantBuffer<SplatComputePushConstants> pc;

[[vk::binding(0, 1)]] StructuredBuffer<Gaussian>              inputGaussians;
[[vk::binding(1, 1)]] RWStructuredBuffer<ProjectedSplat2D>    projectedSplats;
[[vk::binding(2, 1)]] RWStructuredBuffer<DrawIndirectCommand> drawIndirectCmd;
[[vk::binding(3, 1)]] RWStructuredBuffer<uint>                sortKeys;
[[vk::binding(4, 1)]] RWStructuredBuffer<uint>                sortValues;

static const float SH_C0 = 0.28209479177387814;
static const float SH_C1 = 0.4886025119029199;
static const float SH_C2_0 =  1.0925484305920792;
static const float SH_C2_1 = -1.0925484305920792;
static const float SH_C2_2 =  0.31539156525252005;
static const float SH_C2_3 = -1.0925484305920792;
static const float SH_C2_4 =  0.5462742152960396;
static const float SH_C3_0 = -0.5900435899266435;
static const float SH_C3_1 =  2.890611442640554;
static const float SH_C3_2 = -0.4570457994644658;
static const float SH_C3_3 =  0.3731763325901154;
static const float SH_C3_4 = -0.4570457994644658;
static const float SH_C3_5 =  1.445305721320277;
static const float SH_C3_6 = -0.5900435899266435;

// Interleaved 15 x RGB layout: f_rest[coeff * 3 + channel].
// If P3 stores raw .ply channel-planar layout (15 R, 15 G, 15 B), swap to:
//   return float3(g.f_rest[idx], g.f_rest[15 + idx], g.f_rest[30 + idx]);
float3 loadSHCoeff(Gaussian g, uint idx)
{
    uint base = idx * 3;
    return float3(g.f_rest[base], g.f_rest[base + 1], g.f_rest[base + 2]);
}

float3 evaluateSH(Gaussian g, float3 dir)
{
    float3 result = SH_C0 * g.f_dc;

    float x = dir.x;
    float y = dir.y;
    float z = dir.z;

    // Degree 1 (indices 0..2)
    result = result
        - SH_C1 * y * loadSHCoeff(g, 0)
        + SH_C1 * z * loadSHCoeff(g, 1)
        - SH_C1 * x * loadSHCoeff(g, 2);

    // Degree 2 (indices 3..7)
    float xx = x * x;
    float yy = y * y;
    float zz = z * z;
    float xy = x * y;
    float yz = y * z;
    float xz = x * z;

    result = result
        + SH_C2_0 * xy * loadSHCoeff(g, 3)
        + SH_C2_1 * yz * loadSHCoeff(g, 4)
        + SH_C2_2 * (2.0 * zz - xx - yy) * loadSHCoeff(g, 5)
        + SH_C2_3 * xz * loadSHCoeff(g, 6)
        + SH_C2_4 * (xx - yy) * loadSHCoeff(g, 7);

    // Degree 3 (indices 8..14)
    result = result
        + SH_C3_0 * y * (3.0 * xx - yy) * loadSHCoeff(g, 8)
        + SH_C3_1 * xy * z * loadSHCoeff(g, 9)
        + SH_C3_2 * y * (4.0 * zz - xx - yy) * loadSHCoeff(g, 10)
        + SH_C3_3 * z * (2.0 * zz - 3.0 * xx - 3.0 * yy) * loadSHCoeff(g, 11)
        + SH_C3_4 * x * (4.0 * zz - xx - yy) * loadSHCoeff(g, 12)
        + SH_C3_5 * z * (xx - yy) * loadSHCoeff(g, 13)
        + SH_C3_6 * x * (xx - 3.0 * yy) * loadSHCoeff(g, 14);

    result += 0.5;
    return max(result, float3(0.0, 0.0, 0.0));
}

// Unit quaternion (x, y, z, w) -> 3x3 rotation matrix (column-vector convention: mul(R, v)).
float3x3 quatToMat3(float4 q)
{
    float lenSq = dot(q, q);
    float4 n = (lenSq > 1e-12) ? (q * rsqrt(lenSq)) : float4(0.0, 0.0, 0.0, 1.0);
    float x = n.x;
    float y = n.y;
    float z = n.z;
    float w = n.w;

    return float3x3(
        1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y - w * z),       2.0 * (x * z + w * y),
        2.0 * (x * y + w * z),       1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z - w * x),
        2.0 * (x * z - w * y),       2.0 * (y * z + w * x),       1.0 - 2.0 * (x * x + y * y)
    );
}

[shader("compute")]
[numthreads(256, 1, 1)]
void computeMain(uint3 tid : SV_DispatchThreadID)
{
    uint idx = tid.x;
    if (idx >= pc.numGaussians)
    {
        return;
    }

    Gaussian g = inputGaussians[idx];

    // 1. Alpha culling
    if (g.opacity < (1.0 / 255.0))
    {
        return;
    }

    // 2. View-space & frustum culling
    // Camera view is right-handed (Z-up world, forward = -Z in view space).
    float4 viewPos = mul(frame.view, float4(g.center, 1.0));
    float viewDepth = -viewPos.z;
    if (viewDepth <= 0.1)
    {
        return;
    }

    float4 clipPos = mul(frame.proj, viewPos);
    if (clipPos.w <= 0.0)
    {
        return;
    }

    float3 ndc = clipPos.xyz / clipPos.w;
    if (abs(ndc.x) > 1.3 || abs(ndc.y) > 1.3 || ndc.z < 0.0 || ndc.z > 1.0)
    {
        return;
    }

    // 3. EWA 3D-to-2D covariance projection: Sigma_2D = (J * W * Sigma * W^T * J^T)_2x2 + 0.3 * I
    float3x3 R = quatToMat3(g.rotation);
    float3x3 S = float3x3(
        g.scale.x, 0.0,       0.0,
        0.0,       g.scale.y, 0.0,
        0.0,       0.0,       g.scale.z
    );
    float3x3 M = mul(R, S);
    float3x3 Sigma = mul(M, transpose(M));

    float width  = frame.viewport.x;
    float height = frame.viewport.y;
    float fx     = frame.viewport.z;
    float fy     = frame.viewport.w;
    if (width <= 0.0 || height <= 0.0 || fx <= 0.0 || fy <= 0.0)
    {
        return;
    }

    // Clamp view-space tangents to avoid extreme Jacobian stretching near frustum edges.
    float limX = 1.3 * (0.5 * width / fx);
    float limY = 1.3 * (0.5 * height / fy);
    float tx = clamp(viewPos.x / viewDepth, -limX, limX) * viewDepth;
    float ty = clamp(viewPos.y / viewDepth, -limY, limY) * viewDepth;

    // Perspective Jacobian J = d(u, v) / d(tx, ty, tz) with u = fx * tx / (-tz), v = fy * ty / (-tz).
    float invZ  = 1.0 / viewDepth;
    float invZ2 = invZ * invZ;
    float3x3 J = float3x3(
        fx * invZ, 0.0,       fx * tx * invZ2,
        0.0,       fy * invZ, fy * ty * invZ2,
        0.0,       0.0,       0.0
    );

    float3x3 W = (float3x3)frame.view;
    float3x3 T = mul(J, W);
    float3x3 cov = mul(T, mul(Sigma, transpose(T)));

    // Low-pass filter (+0.3 * I) prevents degenerate zero-determinant ellipses.
    float a = cov[0][0] + 0.3;
    float b = cov[0][1];
    float c = cov[1][1] + 0.3;

    float det = a * c - b * b;
    if (det <= 1e-6)
    {
        return;
    }

    float invDet = 1.0 / det;
    float3 conic = float3(c * invDet, -b * invDet, a * invDet);

    // 4. Method 2 (Scthe Blog): Eigenvalues & NaN-safe principal eigenvectors for 3-sigma oriented quad axes.
    float mid = 0.5 * (a + c);
    float disc = sqrt(max(0.0, mid * mid - det));
    float lambda1 = max(0.1, mid + disc);
    float lambda2 = max(0.1, mid - disc);

    float2 v1;
    if (abs(b) > 1e-6)
    {
        v1 = normalize(float2(b, lambda1 - a));
    }
    else
    {
        v1 = (a >= c) ? float2(1.0, 0.0) : float2(0.0, 1.0);
    }
    float2 v2 = float2(-v1.y, v1.x);

    float2 pxToNdc = float2(2.0 / width, 2.0 / height);
    float2 majorAxis = (3.0 * sqrt(lambda1) * v1) * pxToNdc;
    float2 minorAxis = (3.0 * sqrt(lambda2) * v2) * pxToNdc;

    // 5. View-dependent Spherical Harmonics evaluation (degrees 0..3)
    float3 toSplat = g.center - frame.cameraPos.xyz;
    float distSq = dot(toSplat, toSplat);
    float3 viewDir = (distSq > 1e-12) ? (toSplat * rsqrt(distSq)) : float3(0.0, 0.0, 1.0);
    float3 rgb = evaluateSH(g, viewDir);

    // 6. Atomic compaction & back-to-front sort key emission
    uint slot;
    InterlockedAdd(drawIndirectCmd[0].instanceCount, 1, slot);

    ProjectedSplat2D outSplat;
    outSplat.ndcCenterDepth = float4(ndc.x, ndc.y, ndc.z, viewDepth);
    outSplat.axes           = float4(majorAxis.x, majorAxis.y, minorAxis.x, minorAxis.y);
    outSplat.conicOpacity   = float4(conic.x, conic.y, conic.z, g.opacity);
    outSplat.color          = float4(rgb.x, rgb.y, rgb.z, 1.0);
    projectedSplats[slot]   = outSplat;

    // Positive IEEE-754 float bits preserve order; bitwise inversion makes ascending radix sort
    // produce descending depth (farthest splat first -> back-to-front blending).
    sortKeys[slot]   = ~asuint(viewDepth);
    sortValues[slot] = slot;
}
