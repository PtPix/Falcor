#include "../Path.slangh"

PathResult integrate(uint2 pixel, uint2 size, HitInfo hit, float3 dir)
{
    return tracePath(pixel, size, hit, dir, bounces);
}
