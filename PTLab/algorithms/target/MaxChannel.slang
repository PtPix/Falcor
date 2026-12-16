// Give saturated reds and blues more weight than a luminance target would.
float targetDensity(float3 rgb)
{
    return max(rgb.r, max(rgb.g, rgb.b));
}
