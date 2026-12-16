// @param spatialRadius 4 1 16
float3 directLighting(ShadingData sd, IMaterialInstance material, bool primary, int2 previous,
                      float4 expected, uint2 size, inout SampleGenerator rng, out Reservoir result)
{
    Stream stream = drawCandidates(sd, material, candidateCount(primary), rng);
    if (primary && frame > 0 && inside(previous, size))
    {
        reuse(previous, size, expected, sd, material, stream, rng);

        // Fused spatiotemporal reuse reads two neighbours from the previous
        // frame. Reading the current frame would race other raygen threads.
        int radius = int(round(spatialRadius));
        int2 offset = int2(sampleNext2D(rng) * (2 * radius + 1)) - radius;
        if (all(offset == 0)) offset.x = 1;
        reuse(previous + offset, size, expected, sd, material, stream, rng);
        reuse(previous - offset, size, expected, sd, material, stream, rng);
    }
    return shadeWinner(stream, sd, material, result);
}
