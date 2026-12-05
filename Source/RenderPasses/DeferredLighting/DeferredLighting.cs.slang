// ---------------------------------------------------------------------------
// Inputs
// ---------------------------------------------------------------------------
Texture2D<float> gDepth;
Texture2D<float4> gGbuffer0;
Texture2D<float4> gGbuffer1;
Texture2D<float4> gGbuffer2;
Texture2D<float4> gGbuffer3;

// ---------------------------------------------------------------------------
// Output
// ---------------------------------------------------------------------------
RWTexture2D<float4> gColor;

// ---------------------------------------------------------------------------
// Uniforms
// ---------------------------------------------------------------------------
cbuffer gDeferredLighting
{
    float3 lightDirection;
    float lightIntensity;
    float3 lightColor;
    float padding;
    uint2 frameDim;
    float2 padding1;
    float4x4 invViewProj;
    float3 cameraPosW;
    float padding2;
};

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------
static const float kPi = 3.14159265359;
static const float kDielectricF0 = 0.08f;
static const float kRoughnessMin = 0.04f;

// ---------------------------------------------------------------------------
// BRDF terms
// ---------------------------------------------------------------------------

// Trowbridge-Reitz (GGX) normal distribution function.
float distributionGGX(float NdotH, float alpha)
{
    float a2 = alpha * alpha;
    float d = NdotH * NdotH * (a2 - 1.0f) + 1.0f;
    return a2 / max(kPi * d * d, 1e-7f);
}

// Smith height-correlated visibility, already divided by 4 * NdotL * NdotV.
// Folding that denominator in here removes a division from the inner loop.
float visibilitySmithGGXCorrelated(float NdotL, float NdotV, float alpha)
{
    float a2 = alpha * alpha;
    float lambdaV = NdotL * sqrt(NdotV * NdotV * (1.0f - a2) + a2);
    float lambdaL = NdotV * sqrt(NdotL * NdotL * (1.0f - a2) + a2);
    return 0.5f / max(lambdaV + lambdaL, 1e-7f);
}

// Schlick's approximation of the Fresnel term.
float3 fresnelSchlick(float3 f0, float u)
{
    float f = pow(1.0f - u, 5.0f);
    return f0 + (1.0f - f0) * f;
}

// ---------------------------------------------------------------------------
// Position reconstruction
// ---------------------------------------------------------------------------
float3 reconstructPositionW(uint2 pixel, float deviceZ)
{
    float2 uv = (float2(pixel) + 0.5f) / float2(frameDim);
    float2 ndc = float2(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f);

    float4 worldH = mul(invViewProj, float4(ndc, deviceZ, 1.0f));
    return worldH.xyz / worldH.w;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
[numthreads(8, 8, 1)]
void main(uint3 threadId: SV_DispatchThreadID)
{
    uint2 pixel = threadId.xy;
    if (any(pixel >= frameDim))
    {
        return;
    }

    float deviceZ = gDepth.Load(int3(pixel, 0));

    if (deviceZ >= 1.0f)
    {
        gColor[pixel] = float4(0.0f, 0.0f, 0.0f, 1.0f);
        return;
    }

    // Decode G-Buffer
    float3 baseColor = gGbuffer0.Load(int3(pixel, 0)).rgb;

    float4 g1 = gGbuffer1.Load(int3(pixel, 0));
    float metallic = saturate(g1.r);
    float roughness = max(g1.g, kRoughnessMin);
    float specular = g1.b;

    float3 emissive = gGbuffer3.Load(int3(pixel, 0)).rgb;

    float3 N = gGbuffer2.Load(int3(pixel, 0)).rgb;
    float normalLength = length(N);
    N = normalLength > 1e-6 ? N / normalLength : float3(0.0f, 0.0f, 1.0f);

    // Reconstruct position in world space
    float3 P = reconstructPositionW(pixel, deviceZ);
    float3 V = normalize(cameraPosW - P);

    // Rebuild BRDF parameters
    float3 f0 = lerp(specular * kDielectricF0, baseColor, metallic);
    float3 diffuseColor = baseColor * (1.0f - metallic);
    
    float alpha = roughness * roughness;
    float NdotV = saturate(dot(N, V));
    
    // Light
    float3 L = normalize(-lightDirection);
    float3 H = normalize(V + L);
    
    float NdotL = saturate(dot(N, L));
    float NdotH = saturate(dot(N, H));
    float VdotH = saturate(dot(V, H));

    float3 radiance = lightColor * lightIntensity;

    float D = distributionGGX(NdotH, alpha);

    float3 F = fresnelSchlick(f0, VdotH);
    float3 kD = (1.0f - F) * (1.0f - metallic);

    float3 specularTerm = D * visibilitySmithGGXCorrelated(NdotL, NdotV, alpha) * F;
    float3 diffuseTerm = kD * diffuseColor / kPi;

    float3 color = (diffuseTerm + specularTerm) * radiance * NdotL + emissive;

    gColor[pixel] = float4(color, 1.0f);
}

































