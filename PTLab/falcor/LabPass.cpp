#include "LabPass.h"
#include "RenderGraph/RenderPassHelpers.h"
#include "RenderGraph/RenderPassStandardFlags.h"
#include "Utils/Sampling/SampleGeneratorType.slangh"

extern "C" FALCOR_API_EXPORT void registerPlugin(Falcor::PluginRegistry& registry)
{
    registry.registerClass<Falcor::RenderPass, ptlab::LabPass>();
}

namespace ptlab
{
LabPass::LabPass(ref<Device> device, const Properties& props) : RenderPass(device)
{
    mPresets.directory = mAlgorithms.root / "experiments";
    if (auto path = getEnvironmentVariable("PTLAB_EXPERIMENT_DIR"))
        mPresets.directory = *path;
    mPresets.refresh();
    mAlgorithms.scan();
    setProperties(props);
}

void LabPass::setProperties(const Properties& props)
{
    if (props.get("rescan", false))
        rescan();
    auto next = props.has("loadPreset") ? mPresets.load(mAlgorithms, props.get<std::string>("loadPreset")) : mExperiment;
    next.apply(mAlgorithms, props);
    if (props.has("savePreset"))
        mPresets.save(next, props.get<std::string>("savePreset"));

    // Moving the divider or inspecting a debug view should never restart accumulation.
    mReset |= mFailed || next.compare != mExperiment.compare || next.seed != mExperiment.seed ||
              next.left.serialize() != mExperiment.left.serialize() || next.right.serialize() != mExperiment.right.serialize();
    mExperiment = std::move(next);
    mFailed = false;
}

void LabPass::rescan()
{
    Algorithms algorithms;
    algorithms.scan();
    auto next = mExperiment;
    for (auto* v : {&next.left, &next.right})
    {
        for (auto& slot : kSlots)
        {
            auto& id = v->selected.at(slot.key);
            if (!algorithms.groups.at(slot.key).count(id))
            {
                logWarning("PTLab: {} was removed. Restoring {}.", id, slot.initial);
                id = slot.initial;
            }
        }
        algorithms.apply(*v, {});
    }
    mAlgorithms = std::move(algorithms);
    mExperiment = std::move(next);
    mPresets.refresh();
    mTraces.clear();
    mResolves.clear();
    mComposite = nullptr;
    mReset = true;
    mFailed = false;
    mMessage = "Algorithms and presets reloaded.";
}

void LabPass::onHotReload(HotReloadFlags)
{
    try
    {
        rescan();
    }
    catch (const std::exception& e)
    {
        mMessage = e.what();
        logWarning("PTLab: {}", mMessage);
    }
}

void LabPass::renderUI(Gui::Widgets& ui)
{
    try
    {
        if (ui.button("Rescan (F5)"))
            rescan();
        if (ui.button("Reset", true))
            mReset = true;
        if (auto group = ui.group("Experiments"))
        {
            if (!mPresets.names.empty())
            {
                group.dropdown("Saved", mPresets.names, mPresets.index);
                if (group.button("Load preset"))
                {
                    const auto& name = mPresets.names.at(mPresets.index).label;
                    mExperiment = mPresets.load(mAlgorithms, name);
                    mMessage = "Loaded " + name;
                    mReset = true;
                }
            }
            group.textbox("New name", mPresets.name);
            if (group.button("Save preset"))
            {
                mPresets.save(mExperiment, mPresets.name);
                mMessage = "Saved " + mPresets.name + ".json";
            }
        }
        mReset |= mExperiment.draw(ui, mAlgorithms);
        if (mReset)
            mFailed = false;
    }
    catch (const std::exception& e)
    {
        mMessage = e.what();
    }
    ui.text(fmt::format("Frames since reset: {}", mFrame));
    if (!mMessage.empty())
        ui.textWrapped(mMessage.substr(0, 500));
}

RenderPassReflection LabPass::reflect(const CompileData&)
{
    RenderPassReflection r;
    addRenderPassInputs(r, {{"vbuffer", "", "Primary hit"}, {"viewW", "", "Direction to camera"}, {"mvec", "", "Previous UV - current UV"}});
    addRenderPassOutputs(r, {{"color", "", "Linear radiance or selected debug view", false, ResourceFormat::RGBA32Float}});
    return r;
}

void LabPass::setScene(RenderContext*, const ref<Scene>& scene)
{
    mScene = scene;
    mTraces.clear();
    mFailed = false;
    mReset = true;
}

void LabPass::onSceneUpdates(RenderContext*, IScene::UpdateFlags updates)
{
    using U = IScene::UpdateFlags;
    if (is_set(updates, U::RecompileNeeded | U::GeometryChanged))
        mTraces.clear();
    mReset |= (updates & ~(U::CameraMoved | U::CameraPropertiesChanged)) != U::None;
    if (mScene && is_set(updates, U::CameraPropertiesChanged))
    {
        using C = Camera::Changes;
        mReset |= (mScene->getCamera()->getChanges() & ~(C::History | C::Jitter | C::Movement)) != C::None;
    }
}

LabPass::Trace LabPass::createTrace(const Variant& variant)
{
    const auto meshes = mScene->getGeometryIDs(Scene::GeometryType::TriangleMesh);
    FALCOR_CHECK(meshes.size() == mScene->getGeometryCount(), "PTLab supports triangle meshes only.");
    ProgramDesc desc;
    desc.addShaderModules(mScene->getShaderModules());
    desc.addShaderModule(mAlgorithms.compose(variant, false));
    desc.setMaxPayloadSize(16);
    desc.setMaxAttributeSize(mScene->getRaytracingMaxAttributeSize());
    desc.setMaxTraceRecursionDepth(1);

    auto table = RtBindingTable::create(1, 1, mScene->getGeometryCount());
    table->setRayGen(desc.addRayGen("rayGen"));
    table->setMiss(0, desc.addMiss("miss"));
    table->setHitGroup(0, meshes, desc.addHitGroup("closestHit", "anyHit"));

    auto program = Program::create(mpDevice, desc, mScene->getSceneDefines());
    program->addDefine("SAMPLE_GENERATOR_TYPE", std::to_string(SAMPLE_GENERATOR_UNIFORM));
    program->addDefine("PAD_RANDOM_NUMBERS", "0");
    program->setTypeConformances(mScene->getTypeConformances());
    return {program, RtProgramVars::create(mpDevice, program, table)};
}

void LabPass::allocate(Lane& lane)
{
    auto texture = [&](ResourceFormat format)
    {
        return mpDevice->createTexture2D(mSize.x, mSize.y, format, 1, 1, nullptr,
            ResourceBindFlags::ShaderResource | ResourceBindFlags::UnorderedAccess);
    };
    if (!mRaw)
        mRaw = texture(ResourceFormat::RGBA32Float);
    if (!lane.current.color)
    {
        for (auto* history : {&lane.previous, &lane.current})
        {
            history->reservoir = texture(ResourceFormat::RGBA32Uint);
            history->guide = texture(ResourceFormat::RGBA16Float);
            history->color = texture(ResourceFormat::RGBA32Float);
        }
    }
    if (mExperiment.compare && !lane.display)
        lane.display = texture(ResourceFormat::RGBA32Float);
}

void LabPass::run(RenderContext* context, const RenderData& data, const Variant& v, Lane& lane, const ref<Texture>& output)
{
    // Programs can be shared. Each lane owns its own history and the scratch
    // buffer is reused only after the preceding resolve dispatch has read it.
    auto& trace = mTraces[v.key(false)];
    if (!trace.program)
        trace = createTrace(v);
    auto& resolve = mResolves[v.key(true)];
    if (!resolve)
    {
        ProgramDesc desc;
        desc.addShaderModule(mAlgorithms.compose(v, true)).csEntry("main");
        resolve = ComputePass::create(mpDevice, desc);
    }

    auto& camera = mScene->getCamera()->getData();
    bool moved = mHistoryViewProj != camera.viewProjMatNoJitter;
    uint32_t age = moved && mAlgorithms.resetOnCameraMove(v) ? 0u : mFrame;
    auto rt = trace.vars->getRootVar();
    auto cb = rt["Params"];
    cb["frame"] = age;
    cb["sampleIndex"] = mExperiment.seed + mFrame;
    cb["candidates"] = v.candidates;
    cb["bounces"] = v.bounces;
    cb["importance"] = v.importance;
    cb["analytic"] = mScene->useAnalyticLights();
    cb["emissive"] = mScene->getRenderSettings().useEmissiveLights;
    cb["environment"] = mScene->useEnvLight();
    cb["background"] = mScene->useEnvBackground();
    rt["hits"] = data.getTexture("vbuffer");
    rt["viewW"] = data.getTexture("viewW");
    rt["motion"] = data.getTexture("mvec");
    rt["oldReservoir"] = lane.previous.reservoir;
    rt["oldGuide"] = lane.previous.guide;
    rt["newReservoir"] = lane.current.reservoir;
    rt["guide"] = lane.current.guide;
    rt["raw"] = mRaw;
    mAlgorithms.bind(v, false, rt);
    mScene->raytrace(context, trace.program.get(), trace.vars, uint3(mSize, 1));

    auto cs = resolve->getRootVar();
    cs["Params"]["size"] = mSize;
    cs["Params"]["frame"] = age;
    cs["Params"]["view"] = mExperiment.view;
    cs["raw"] = mRaw;
    cs["motion"] = data.getTexture("mvec");
    cs["reservoir"] = lane.current.reservoir;
    cs["guide"] = lane.current.guide;
    cs["oldColor"] = lane.previous.color;
    cs["newColor"] = lane.current.color;
    cs["outputColor"] = output;
    mAlgorithms.bind(v, true, cs);
    resolve->execute(context, mSize.x, mSize.y);
    std::swap(lane.previous, lane.current);
}

void LabPass::composite(RenderContext* context, const ref<Texture>& output)
{
    if (!mComposite)
        mComposite = ComputePass::create(mpDevice, mAlgorithms.root / "falcor/Compare.cs.slang");
    auto cs = mComposite->getRootVar();
    cs["Params"]["size"] = mSize;
    cs["Params"]["split"] = mExperiment.split;
    cs["Params"]["difference"] = mExperiment.difference;
    cs["Params"]["gain"] = mExperiment.gain;
    cs["leftImage"] = mLeft.display;
    cs["rightImage"] = mRight.display;
    cs["outputColor"] = output;
    mComposite->execute(context, mSize.x, mSize.y);
}

void LabPass::execute(RenderContext* context, const RenderData& data)
{
    auto output = data.getTexture("color");
    if (!mScene || mFailed)
    {
        context->clearTexture(output.get());
        return;
    }
    const uint2 size(output->getWidth(), output->getHeight());
    if (any(size != mSize))
    {
        mSize = size;
        mLeft = {};
        mRight = {};
        mRaw = nullptr;
        mReset = true;
    }

    auto& dict = data.getDictionary();
    auto flags = dict.getValue(kRenderPassRefreshFlags, RenderPassRefreshFlags::None);
    const auto& camera = mScene->getCamera()->getData();
    // An inactive graph may have missed several camera moves.
    if (mReset || flags != RenderPassRefreshFlags::None || mHistoryViewProj != camera.prevViewProjMatNoJitter)
    {
        dict[kRenderPassRefreshFlags] = flags | RenderPassRefreshFlags::RenderOptionsChanged;
        mFrame = 0;
        mReset = false;
    }

    try
    {
        allocate(mLeft);
        run(context, data, mExperiment.left, mLeft, mExperiment.compare ? mLeft.display : output);
        if (mExperiment.compare)
        {
            allocate(mRight);
            run(context, data, mExperiment.right, mRight, mRight.display);
            composite(context, output);
        }
        else
        {
            mRight = {};
            mLeft.display = nullptr;
        }
        ++mFrame;
        mHistoryViewProj = camera.viewProjMatNoJitter;
    }
    catch (const std::exception& e)
    {
        if (getEnvironmentVariable("PTLAB_OUTPUT"))
            throw;
        mFailed = true;
        mMessage = std::string("Fix the shader and press F5. ") + e.what();
        logError("PTLab: {}", mMessage);
        context->clearTexture(output.get());
    }
}
} // namespace ptlab
