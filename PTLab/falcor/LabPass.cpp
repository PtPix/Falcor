#include "LabPass.h"
#include "RenderGraph/RenderPassHelpers.h"
#include "RenderGraph/RenderPassStandardFlags.h"
#include "Utils/Sampling/SampleGeneratorType.slangh"

extern "C" FALCOR_API_EXPORT void registerPlugin(PluginRegistry& registry)
{
    registry.registerClass<RenderPass, LabPass>();
}

namespace
{
const Gui::DropdownList kDirect = {{0, "Uniform"}, {1, "RIS"}, {2, "ReSTIR DI (T)"}, {3, "ReSTIR DI (T+S)"}};
const Gui::DropdownList kTemporal = {{0, "Off"}, {1, "Progressive"}, {2, "Reprojected EMA"}};
const Gui::DropdownList kView = {{0, "Beauty"}, {1, "Raw"}, {2, "Raw | Beauty"}, {3, "Normal"}, {4, "Light ID"}, {5, "History valid"}};

uint32_t choice(const Properties& props, const char* key, const Gui::DropdownList& choices, uint32_t fallback)
{
    auto name = props.get<std::string>(key, choices.at(fallback).label);
    for (const auto& entry : choices)
        if (entry.label == name)
            return entry.value;
    FALCOR_THROW("PTLab: invalid {} '{}'", key, name);
}

std::filesystem::path shader(const char* file)
{
    const auto path = std::filesystem::path("PTLab/falcor") / file;
    return isDevelopmentMode() ? getProjectDirectory() / path : path;
}
} // namespace

void LabPass::setProperties(const Properties& props)
{
    const auto known = getProperties();
    for (const auto& [key, value] : props)
        FALCOR_CHECK(known.has(key), "Unknown PTLab property '{}'", key);

    mDirect = choice(props, "direct", kDirect, mDirect);
    mTemporal = choice(props, "temporal", kTemporal, mTemporal);
    mView = choice(props, "view", kView, mView);
    mCandidates = std::clamp(props.get("candidates", mCandidates), 1u, 32u);
    mBounces = std::min(props.get("bounces", mBounces), 8u);
    mImportance = props.get("importance", mImportance);
    mStratified = props.get("stratified", mStratified);
    mFilter = props.get("filter", mFilter);
    mReset = true;
}

Properties LabPass::getProperties() const
{
    Properties props;
    props["direct"] = kDirect[mDirect].label;
    props["temporal"] = kTemporal[mTemporal].label;
    props["view"] = kView[mView].label;
    props["candidates"] = mCandidates;
    props["bounces"] = mBounces;
    props["importance"] = mImportance;
    props["stratified"] = mStratified;
    props["filter"] = mFilter;
    return props;
}

void LabPass::renderUI(Gui::Widgets& ui)
{
    mReset |= ui.dropdown("Direct light", kDirect, mDirect);
    ui.tooltip("Uniform draws one light. RIS draws several. T reuses history. T+S adds nearby history.", true);
    if (mDirect != 0)
    {
        mReset |= ui.var("Candidates", mCandidates, 1u, 32u);
        mReset |= ui.checkbox("Stratify light draws", mStratified);
    }
    mReset |= ui.var("Indirect bounces", mBounces, 0u, 8u);
    mReset |= ui.checkbox("BSDF importance sampling", mImportance);
    mReset |= ui.dropdown("Color history", kTemporal, mTemporal);
    mReset |= ui.checkbox("Edge-aware filter", mFilter);
    ui.dropdown("View", kView, mView);
    mReset |= ui.button("Reset history");
    ui.text(fmt::format("Frames since reset: {}", mFrame));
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
    mVars = nullptr;
    mTrace = nullptr;
    mReset = true;
}

void LabPass::onSceneUpdates(RenderContext*, IScene::UpdateFlags updates)
{
    using U = IScene::UpdateFlags;
    if (is_set(updates, U::RecompileNeeded | U::GeometryChanged))
    {
        mTrace = nullptr;
        mVars = nullptr;
    }
    // Camera history/jitter changes are reported even on the frame after a move.
    mReset |= (updates & ~(U::CameraMoved | U::CameraPropertiesChanged)) != U::None;
    if (mScene && is_set(updates, U::CameraPropertiesChanged))
    {
        using C = Camera::Changes;
        mReset |= (mScene->getCamera()->getChanges() & ~(C::History | C::Jitter | C::Movement)) != C::None;
    }
}

void LabPass::onHotReload(HotReloadFlags)
{
    mVars = nullptr;
    mTrace = nullptr;
    mResolve = nullptr;
    mReset = true;
}

void LabPass::createPrograms()
{
    const auto meshes = mScene->getGeometryIDs(Scene::GeometryType::TriangleMesh);
    FALCOR_CHECK(meshes.size() == mScene->getGeometryCount(), "PTLab supports triangle meshes only.");
    ProgramDesc desc;
    desc.addShaderModules(mScene->getShaderModules());
    desc.addShaderLibrary(shader("Trace.rt.slang"));
    desc.setMaxPayloadSize(16); // PackedHitInfo
    desc.setMaxAttributeSize(mScene->getRaytracingMaxAttributeSize());
    desc.setMaxTraceRecursionDepth(1);

    auto table = RtBindingTable::create(1, 1, mScene->getGeometryCount());
    table->setRayGen(desc.addRayGen("rayGen"));
    table->setMiss(0, desc.addMiss("miss"));
    table->setHitGroup(0, meshes, desc.addHitGroup("closestHit", "anyHit"));

    mTrace = Program::create(mpDevice, desc, mScene->getSceneDefines());
    mTrace->addDefine("SAMPLE_GENERATOR_TYPE", std::to_string(SAMPLE_GENERATOR_UNIFORM));
    mTrace->addDefine("PAD_RANDOM_NUMBERS", "0");
    mTrace->setTypeConformances(mScene->getTypeConformances());
    mVars = RtProgramVars::create(mpDevice, mTrace, table);
    mResolve = ComputePass::create(mpDevice, shader("Resolve.cs.slang"));
}

void LabPass::resize(uint2 size)
{
    mSize = size;
    auto texture = [&](ResourceFormat format)
    {
        return mpDevice->createTexture2D(size.x, size.y, format, 1, 1, nullptr,
            ResourceBindFlags::ShaderResource | ResourceBindFlags::UnorderedAccess);
    };
    mRaw = texture(ResourceFormat::RGBA32Float);
    for (auto* frame : {&mPrevious, &mCurrent})
    {
        frame->reservoir = texture(ResourceFormat::RGBA32Uint);
        frame->guide = texture(ResourceFormat::RGBA16Float);
        frame->color = texture(ResourceFormat::RGBA32Float);
    }
    mReset = true;
}

void LabPass::execute(RenderContext* context, const RenderData& data)
{
    auto output = data.getTexture("color");
    if (!mScene)
    {
        context->clearTexture(output.get());
        return;
    }
    if (!mTrace)
        createPrograms();
    const uint2 size(output->getWidth(), output->getHeight());
    if (any(size != mSize))
        resize(size);

    auto& dict = data.getDictionary();
    auto flags = dict.getValue(kRenderPassRefreshFlags, RenderPassRefreshFlags::None);
    // A graph can sit inactive during comparison. Motion vectors refer only to
    // the preceding camera, which need not be the one that produced our history.
    const auto& camera = mScene->getCamera()->getData();
    const auto& expected = mTemporal == 1 ? camera.viewProjMatNoJitter : camera.prevViewProjMatNoJitter;
    if (mReset || flags != RenderPassRefreshFlags::None || mHistoryViewProj != expected)
    {
        dict[kRenderPassRefreshFlags] = flags | RenderPassRefreshFlags::RenderOptionsChanged;
        mFrame = 0;
        mReset = false;
    }

    auto rt = mVars->getRootVar();
    auto cb = rt["Params"];
    cb["frame"] = mFrame;
    cb["directMode"] = mDirect;
    cb["candidates"] = mCandidates;
    cb["bounces"] = mBounces;
    cb["importance"] = mImportance;
    cb["stratified"] = mStratified;
    cb["analytic"] = mScene->useAnalyticLights();
    cb["emissive"] = mScene->getRenderSettings().useEmissiveLights;
    cb["environment"] = mScene->useEnvLight();
    cb["background"] = mScene->useEnvBackground();
    rt["hits"] = data.getTexture("vbuffer");
    rt["viewW"] = data.getTexture("viewW");
    rt["motion"] = data.getTexture("mvec");
    rt["oldReservoir"] = mPrevious.reservoir;
    rt["oldGuide"] = mPrevious.guide;
    rt["newReservoir"] = mCurrent.reservoir;
    rt["guide"] = mCurrent.guide;
    rt["raw"] = mRaw;
    mScene->raytrace(context, mTrace.get(), mVars, uint3(size, 1));

    auto cs = mResolve->getRootVar();
    cs["Params"]["size"] = size;
    cs["Params"]["frame"] = mFrame;
    cs["Params"]["mode"] = mTemporal;
    cs["Params"]["filterEnabled"] = mFilter;
    cs["Params"]["view"] = mView;
    cs["raw"] = mRaw;
    cs["motion"] = data.getTexture("mvec");
    cs["reservoir"] = mCurrent.reservoir;
    cs["guide"] = mCurrent.guide;
    cs["oldColor"] = mPrevious.color;
    cs["newColor"] = mCurrent.color;
    cs["outputColor"] = output;
    mResolve->execute(context, size.x, size.y);

    std::swap(mPrevious, mCurrent);
    ++mFrame;
    mHistoryViewProj = camera.viewProjMatNoJitter;
}
