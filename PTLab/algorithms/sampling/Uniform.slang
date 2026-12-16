LightProposal proposeLight(uint i, uint count, uint lightCount, inout SampleGenerator rng)
{
    float u = sampleNext1D(rng);
    return uniformLight(u, lightCount, rng);
}
