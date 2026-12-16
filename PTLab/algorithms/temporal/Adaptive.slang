// @param responsiveness 0.5 0 1
float4 resolveColor(uint2 pixel, float3 current)
{
    float4 history;
    if (!reprojectColor(pixel, history)) return float4(current, 1.f);

    // Estimate a plausible brightness interval from the same surface. A single
    // noisy draw should not force a reset when history fits its neighbours.
    float3 luma = float3(0.2126f, 0.7152f, 0.0722f);
    float low = dot(current, luma);
    float high = low;
    float4 center = guide[pixel];
    for (int y = -1; y <= 1; ++y)
    for (int x = -1; x <= 1; ++x)
    {
        int2 p = int2(pixel) + int2(x, y);
        if (!inside(p, size)) continue;
        if (!compatible(center, guide[p])) continue;
        float value = dot(raw[p].rgb, luma);
        low = min(low, value);
        high = max(high, value);
    }

    // Raise the current frame's weight for fast motion or stale illumination.
    // With zero responsiveness this matches the default 24-frame EMA.
    float prior = dot(history.rgb, luma);
    float error = abs(prior - clamp(prior, low, high)) / max(0.05f, max(prior, low));
    float speed = saturate(length(motion[pixel] * float2(size)) / 8.f);
    float alpha = lerp(1.f / 24.f, 0.5f, responsiveness * max(speed, error));
    return blendHistory(history, current, 1.f / alpha);
}
