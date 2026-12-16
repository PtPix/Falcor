// Both inputs cover the full viewport. Moving the divider never changes sampling.
cbuffer Params
{
    uint2 size;
    float split;
    bool difference;
    float gain;
}

Texture2D<float4> leftImage;
Texture2D<float4> rightImage;
RWTexture2D<float4> outputColor;

[numthreads(8, 8, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    uint2 p = tid.xy;
    if (any(p >= size)) return;

    float3 a = leftImage[p].rgb;
    float3 b = rightImage[p].rgb;
    float3 color = p.x + 0.5f < split * size.x ? a : b;
    if (difference) color = abs(a - b) * gain;
    outputColor[p] = float4(color, 1.f);
}
