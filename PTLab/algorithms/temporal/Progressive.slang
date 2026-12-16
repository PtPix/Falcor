// @resetOnCameraMove
// Running arithmetic mean at a fixed pixel. The host resets frame on camera moves.
float4 resolveColor(uint2 pixel, float3 current)
{
    if (frame == 0) return float4(current, 1.f);
    float4 history = oldColor[pixel];
    float count = history.a + 1.f;
    return float4(lerp(history.rgb, current, 1.f / count), count);
}
