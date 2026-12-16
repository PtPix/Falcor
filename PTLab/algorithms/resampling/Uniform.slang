// Single-sample next event estimation is RIS with one candidate.
float3 directLighting(ShadingData sd, IMaterialInstance material, bool primary, int2 previous,
                      float4 expected, uint2 size, inout SampleGenerator rng, out Reservoir result)
{
    Stream stream = drawCandidates(sd, material, 1u, rng);
    return shadeWinner(stream, sd, material, result);
}
