#pragma once

#include "Falcor.h"
#include "RenderGraph/RenderPass.h"

using namespace Falcor;

class DeferredLightingPass : public RenderPass
{
public:
    FALCOR_PLUGIN_CLASS(DeferredLightingPass, "DeferredLightingPass", "Single directional light deferred shading.");

    static ref<DeferredLightingPass> create(ref<Device> pDevice, const Properties& props)
    {
        return make_ref<DeferredLightingPass>(pDevice, props);
    }

    DeferredLightingPass(ref<Device> pDevice, const Properties& props);

    virtual RenderPassReflection reflect(const CompileData& compileData) override;
    virtual void execute(RenderContext* pRenderContext, const RenderData& renderData) override;
    virtual void renderUI(Gui::Widgets& widget) override;
    virtual void setScene(RenderContext* pRenderContext, const ref<Scene>& pScene) override;
    virtual void onHotReload(HotReloadFlags reloaded) override;

private:
    void createProgram();
    void updateShaderParams(ShaderVar cb, const uint2& frameDim);

    ref<Scene> mpScene;
    ref<Program> mpProgram;
    ref<ProgramVars> mpVars;
    ref<ComputeState> mpState;

    float3 mLightingDirection = float3(0.3f, -0.6f, -0.7f);
    float3 mLightColor = float3(1.0f);
    float mLightIntensity = 4.0f;
};
