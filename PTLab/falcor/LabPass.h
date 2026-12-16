#pragma once
#include "Experiment.h"
#include "RenderGraph/RenderPass.h"

namespace ptlab
{
class LabPass : public RenderPass
{
public:
    FALCOR_PLUGIN_CLASS(LabPass, "PTLab", "Interactive path tracing experiments");

    static ref<LabPass> create(ref<Device> device, const Properties& props) { return make_ref<LabPass>(device, props); }
    LabPass(ref<Device> device, const Properties& props);

    RenderPassReflection reflect(const CompileData&) override;
    void setScene(RenderContext*, const ref<Scene>& scene) override;
    void onSceneUpdates(RenderContext*, IScene::UpdateFlags updates) override;
    void onHotReload(HotReloadFlags) override;
    void execute(RenderContext* context, const RenderData& data) override;
    void renderUI(Gui::Widgets& ui) override;
    void setProperties(const Properties& props) override;
    Properties getProperties() const override { return mExperiment.serialize(true); }

private:
    struct History
    {
        ref<Texture> reservoir;
        ref<Texture> guide;
        ref<Texture> color;
    };

    struct Lane
    {
        History previous, current;
        ref<Texture> display;
    };

    struct Trace
    {
        ref<Program> program;
        ref<RtProgramVars> vars;
    };

    void rescan();
    void allocate(Lane& lane);
    Trace createTrace(const Variant& variant);
    void run(RenderContext* context, const RenderData& data, const Variant& variant, Lane& lane, const ref<Texture>& output);
    void composite(RenderContext* context, const ref<Texture>& output);

    Algorithms mAlgorithms;
    Experiment mExperiment;
    Presets mPresets;
    std::string mMessage;
    bool mFailed = false;
    bool mReset = true;

    ref<Scene> mScene;
    std::map<std::string, Trace> mTraces;
    std::map<std::string, ref<ComputePass>> mResolves;
    ref<ComputePass> mComposite;
    Lane mLeft, mRight;
    ref<Texture> mRaw;
    uint2 mSize = {};
    uint32_t mFrame = 0;
    float4x4 mHistoryViewProj = {};
};
} // namespace ptlab
