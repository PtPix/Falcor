#include "PTPayload.slangh"
#include "PTCommon.slangh"

cbuffer CB
{
    uint gFrameCount;
    uint2 gFrameDim;
}

RWTexture2D<float4> gOutputColor;

// Direct Lighting
float3 evalDirectiLighting(const ShadingData sd, const IMaterialInstance mi, inout PathPayload payload)
{
    return float3(0.0f, 0.0f, 0.0f);
}

// Guide Buffer output
void writeGuideBuffers(const ShadingData sd, const uint2 pixel)
{

}

// Ray Scatter
[shader("raygeneration")]
void rayGen()
{
    const uint2 pixel = DispatchRaysIndex().xy;
    const uint2 targetDim = DispatchRaysDimensions().xy;
    if (any(pixel >= targetDim))
    {
        return;
    }

    const Ray primaryRay = gScene.camera.computeRayPinhole(pixel, gFrameDim);

    PathPayload rayData = PathPayload(pixel);
    rayData.origin = primaryRay.origin;
    rayData.direction = primaryRay.dir;

    RayDesc ray;
    ray.Origin = primaryRay.origin;
    ray.Direction = primaryRay.dir;
    ray.TMin = primaryRay.tMin;
    ray.TMax = primaryRay.tMax;

    TraceRay(gScene.rtAccel, RAY_FLAG_NONE, 0xFF, 0, getRayTypeCount(), 0, ray, rayData);

    gOutputColor[pixel] = float4(rayData.radiance, 1.f);
}

// scatter
[shader("miss")]
void scatterMiss(inout PathPayload rayData)
{
    rayData.terminated = true;
    rayData.radiance += rayData.throughput * evalBackground(WorldRayDirection());
}

[shader("anyhit")]
void scatterTriangleAnyHit(inout PathPayload rayData, BuiltInTriangleIntersectionAttributes attribs)
{
    GeometryInstanceID instanceID = getGeometryInstanceID();
    VertexData v = getVertexData(instanceID, PrimitiveIndex(), attribs);
    const uint materialID = gScene.getMaterialID(instanceID);
    if (gScene.materials.alphaTest(v, materialID, 0.f))
        IgnoreHit();
}

[shader("closesthit")]
void scatterTriangleClosestHit(inout PathPayload rayData, BuiltInTriangleIntersectionAttributes attribs)
{
    TriangleHit triangleHit;
    triangleHit.instanceID = getGeometryInstanceID();
    triangleHit.primitiveIndex = PrimitiveIndex();
    triangleHit.barycentrics = attribs.barycentrics;

    ShadingData sd = loadShadingData(HitInfo(triangleHit), WorldRayOrigin(), WorldRayDirection());
    const IMaterialInstance mi = gScene.materials.getMaterialInstance(sd, ExplicitLodTextureSampler(0.f));

#if USE_EMISSIVE_LIGHTS
    rayData.radiance += rayData.throughput * mi.getProperties(sd).emission;
#endif

    writeGuideBuffers(sd, rayData.pixel);

    rayData.radiance += rayData.throughput * evalDirectiLighting(sd, mi, rayData);

    rayData.terminated = true;
    rayData.depth = 1u;
}

// Shadow
[shader("miss")]
void shadowMiss(inout ShadowPayload rayData)
{
    rayData.visible = true;
}

[shader("anyhit")]
void shadowTriangleAnyHit(inout ShadowPayload rayData, BuiltInTriangleIntersectionAttributes attribs)
{
    GeometryInstanceID instanceID = getGeometryInstanceID();
    VertexData v = getVertexData(instanceID, PrimitiveIndex(), attribs);
    const uint materialID = gScene.getMaterialID(instanceID);
    if (gScene.materials.alphaTest(v, materialID, 0.f))
        IgnoreHit();
}






