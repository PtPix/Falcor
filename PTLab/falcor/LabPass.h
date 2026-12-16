#pragma once
#include "Falcor.h"
#include "RenderGraph/RenderPass.h"

using namespace Falcor;

class LabPass : public RenderPass
{
public:
    FALCOR_PLUGIN_CLASS(LabPass, "PTLab", "Interactive path tracing experiments");

    static ref<LabPass> create(ref<Device> device, const Properties& props) { return make_ref<LabPass>(device, props); }
    LabPass(ref<Device> device, const Properties& props) : RenderPass(device) { setProperties(props); }

    RenderPassReflection reflect(const CompileData&) override;
    void setScene(RenderContext*, const ref<Scene>& scene) override;
    void onSceneUpdates(RenderContext*, IScene::UpdateFlags updates) override;
    void onHotReload(HotReloadFlags) override;
    void execute(RenderContext* context, const RenderData& data) override;
    void renderUI(Gui::Widgets& ui) override;
    void setProperties(const Properties& props) override;
    Properties getProperties() const override;

private:
    void createPrograms();
    void resize(uint2 size);

    ref<Scene> mScene;
    ref<Program> mTrace;
    ref<RtProgramVars> mVars;
    ref<ComputePass> mResolve;
    uint2 mSize = {};
    ref<Texture> mRaw;

    // Never read neighbours from a texture being written by this dispatch.
    struct History
    {
        ref<Texture> reservoir;
        ref<Texture> guide;
        ref<Texture> color;
    };
    History mPrevious, mCurrent;
    uint32_t mFrame = 0;
    bool mReset = true;
    float4x4 mHistoryViewProj = {};

    uint32_t mDirect = 3;
    uint32_t mCandidates = 8;
    uint32_t mBounces = 2;
    bool mImportance = true;
    bool mStratified = true;
    uint32_t mTemporal = 2;
    bool mFilter = true;
    uint32_t mView = 0;
};
