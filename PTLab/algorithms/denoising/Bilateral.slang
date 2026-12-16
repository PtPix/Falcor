// @param normalPower 64 1 128
// Cross-bilateral spatial estimate. Restrict the footprint at silhouettes.
float3 filterCurrent(uint2 pixel)
{
    float4 center = guide[pixel];
    if (center.w == 0.f) return raw[pixel].rgb;

    float3 sum = 0.f;
    float total = 0.f;
    float3 peak = 0.f;
    float peakWeight = 0.f;
    float peakLuma = 0.f;
    float3 luma = float3(0.2126f, 0.7152f, 0.0722f);
    for (int y = -2; y <= 2; ++y)
    for (int x = -2; x <= 2; ++x)
    {
        int2 p = int2(pixel) + int2(x, y);
        if (!inside(p, size)) continue;
        float4 other = guide[p];
        if (!compatible(center, other)) continue;
        float weight = exp(-0.25f * (x*x + y*y)) * pow(saturate(dot(center.xyz, other.xyz)), normalPower);
        float3 color = raw[p].rgb;
        sum += weight * color;
        total += weight;
        if (dot(color, luma) > peakLuma)
        {
            peak = color;
            peakWeight = weight;
            peakLuma = dot(color, luma);
        }
    }

    // Biased firefly suppression for the preview only. Compare the brightest draw
    // to its neighbours, leaving broad highlights and the raw estimate intact.
    if (total - peakWeight > 2.f && peakLuma > 0.f)
    {
        float3 neighbours = (sum - peakWeight * peak) / (total - peakWeight);
        float limit = max(0.5f, 8.f * dot(neighbours, luma));
        sum -= peakWeight * peak * saturate(1.f - limit / peakLuma);
    }
    return total > 0.f ? max(0.f, sum / total) : raw[pixel].rgb;
}
