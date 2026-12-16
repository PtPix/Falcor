float3 directLighting(ShadingData sd, IMaterialInstance material, bool primary, int2 previous,
                      float4 expected, uint2 size, inout SampleGenerator rng, out Reservoir result)
{
    Stream stream = drawCandidates(sd, material, candidateCount(primary), rng);
    if (primary && frame > 0)
        reuse(previous, size, expected, sd, material, stream, rng);
    return shadeWinner(stream, sd, material, result);
}
