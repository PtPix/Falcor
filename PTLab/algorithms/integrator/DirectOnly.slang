#include "../Path.slangh"

// Keep primary emission, direct illumination and background. Stop before scatter.
PathResult integrate(uint2 pixel, uint2 size, HitInfo hit, float3 dir)
{
    return tracePath(pixel, size, hit, dir, 0u);
}
