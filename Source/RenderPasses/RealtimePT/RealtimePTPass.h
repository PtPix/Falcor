#pragma once
#include "Falcor.h"
#include "RenderGraph/RenderPass.h"

using namespace Falcor;

class RealtimePTPass : public RenderPass
{
public:
    FALCOR_PLUGIN_CLASS(RealtimePTPass, "RealtimePTPass", "Hardware ray tracing realtime path tracer.");

    static ref<RealtimePTPass> create(ref<Device> pDevice, const Properties& props)
    {
        return make_ref<RealtimePTPass>(pDevice, props);
    }

    RealtimePTPass(ref<Device> pDevice, const Properties& props);

    virtual Properties getProperties() const override;
    virtual RenderPassReflection reflect(const CompileData& compileData) override;
    virtual void execute(RenderContext* pRenderContext, const RenderData& renderData) override;
    virtual void renderUI(Gui::Widgets& widget) override;
    virtual void setScene(RenderContext* pRenderContext, const ref<Scene>& pScene) override;
    virtual void onHotReload(HotReloadFlags reloaded) override;

private:
    void parseProperties(const Properties& props);
    void createProgram();
    void prepareVars();

    ref<Scene> mpScene;
    uint mFrameCount = 0;
    bool mProgramDirty = false;
    std::string mIntegrator = "Naive";

    struct
    {
        ref<Program> pProgram;
        ref<RtBindingTable> pBindingTable;
        ref<RtProgramVars> pVars;
    } mTracer;
};