// Take one draw in each stratum. Their equal mixture assigns 1/N to each light.
LightProposal proposeLight(uint i, uint count, uint lightCount, inout SampleGenerator rng)
{
    float u = (i + sampleNext1D(rng)) / count;
    return uniformLight(u, lightCount, rng);
}
