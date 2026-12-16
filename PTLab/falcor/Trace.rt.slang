#include "Scene/SceneDefines.slangh"
#include "Utils/Math/MathConstants.slangh"

import Scene.Raytracing;
import Scene.Intersection;
import Utils.Sampling.SampleGenerator;
import Utils.Geometry.GeometryHelpers;
import Rendering.Lights.LightHelpers;

cbuffer Params
{
    uint frame;
    uint sampleIndex;
    uint candidates;
    uint bounces;
    bool importance;
    bool analytic;
    bool emissive;
    bool environment;
    bool background;
}

Texture2D<PackedHitInfo> hits;
Texture2D<float4> viewW;
Texture2D<float2> motion;
Texture2D<uint4> oldReservoir;
Texture2D<float4> oldGuide;

RWTexture2D<uint4> newReservoir;
RWTexture2D<float4> guide; // world normal + camera distance
RWTexture2D<float4> raw;   // radiance + valid reprojected surface

#include "Scene.slangh"
#include "../algorithms/Reprojection.slangh"
#include "../interfaces/Trace.slangh"
#include "../algorithms/target/@target.slang"
#include "../algorithms/sampling/@sampling.slang"
#include "../algorithms/Direct.slangh"
#include "../algorithms/resampling/@resampling.slang"
#include "../algorithms/integrator/@integrator.slang"

[shader("raygeneration")]
void rayGen()
{
    uint2 pixel = DispatchRaysIndex().xy;
    uint2 size = DispatchRaysDimensions().xy;
    PathResult result = integrate(pixel, size, HitInfo(hits[pixel]), -viewW[pixel].xyz);
    raw[pixel] = float4(result.radiance, result.historyValid ? 1.f : 0.f);
    guide[pixel] = result.surface;
    newReservoir[pixel] = result.reservoir.pack();
}
