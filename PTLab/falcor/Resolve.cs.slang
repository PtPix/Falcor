cbuffer Params
{
    uint2 size;
    uint frame;
    uint view;
}

Texture2D<float4> raw;
Texture2D<float4> guide;
Texture2D<uint4> reservoir;
Texture2D<float2> motion;
Texture2D<float4> oldColor;
RWTexture2D<float4> newColor;
RWTexture2D<float4> outputColor;

#include "../algorithms/Reprojection.slangh"
#include "../interfaces/Resolve.slangh"
#include "../algorithms/denoising/@denoising.slang"
#include "../algorithms/temporal/@temporal.slang"

float3 display(uint2 pixel, float3 beauty)
{
    if (view == 1 || (view == 2 && pixel.x < size.x / 2)) return raw[pixel].rgb;
    if (view == 3) return guide[pixel].xyz * 0.5f + 0.5f;
    if (view == 4)
    {
        uint4 r = reservoir[pixel];
        return r.w == 0 ? 0.f : frac(float(r.x + 1) * float3(0.618f, 0.375f, 0.742f));
    }
    if (view == 5) return raw[pixel].aaa;
    return beauty;
}

[numthreads(8, 8, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    uint2 pixel = tid.xy;
    if (any(pixel >= size)) return;
    float4 color = resolveColor(pixel, filterCurrent(pixel));
    newColor[pixel] = color;
    outputColor[pixel] = float4(display(pixel, color.rgb), 1.f);
}
