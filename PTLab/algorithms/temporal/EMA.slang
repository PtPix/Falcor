// @param maxHistory 24 1 96
// The running average becomes an exponential moving average once the cap is hit.
float4 resolveColor(uint2 pixel, float3 current)
{
    float4 history;
    if (!reprojectColor(pixel, history)) return float4(current, 1.f);
    return blendHistory(history, current, maxHistory);
}
