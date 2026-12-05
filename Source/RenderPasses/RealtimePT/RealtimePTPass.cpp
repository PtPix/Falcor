#include "RealtimePTPass.h"
#include "RenderGraph/RenderPassHelpers.h"
#include "RenderGraph/RenderPassStandardFlags.h"
#include <map>
#include <string>

extern "C" FALCOR_API_EXPORT void registerPlugin(Falcor::PluginRegistry& registry)
{
    registry.registerClass<RenderPass, RealtimePTPass>();
}

namespace
{

    const ChannelList kOutputChannels = {
    // clang-format off
    { "color", "gOutputColor", "Output color (radiance)", false, ResourceFormat::RGBA32Float },
    // clang-format on
    };

    const char kShaderDir[] = "RenderPasses/RealtimePT/";

    const uint32_t kMaxPayloadSizeBytes = 128u;

    const uint32_t kMaxRecursionDepth = 1u;

    const char kIntegrator[] = "integrator";

    const std::map<std::string, std::string> kIntegratorShaders = {
        {"Naive", "PTIntegratorNaive.rt.slang"},
    };
}

RealtimePTPass::RealtimePTPass(ref<Device> pDevice, const Properties& props) : RenderPass(pDevice)
{
    parseProperties(props);
}

void RealtimePTPass::parseProperties(const Properties& props)
{
for (const auto& [key, value] : props)
    {
if (key == kIntegrator)
        {
            // ConstValue has implicit conversions to both const char* and std::string,
            // so direct assignment makes operator= ambiguous. Specify the type explicitly.
            mIntegrator = value.operator std::string();
        }
        else
        {
            logWarning("Unknown property '{}' in RealtimePTPass properties.", key);
        }
    }

    if (kIntegratorShaders.find(mIntegrator) == kIntegratorShaders.end())
    {
        logWarning("Unknown integrator '{}', falling back to 'Naive'.", mIntegrator);
        mIntegrator = "Naive";
    }
}

Properties RealtimePTPass::getProperties() const
{
    Properties props;
    props[kIntegrator] = mIntegrator;
    return props;
}

RenderPassReflection RealtimePTPass::reflect(const CompileData& compileData)
{
    RenderPassReflection reflector;
    addRenderPassOutputs(reflector, kOutputChannels);
    return reflector;
}

void RealtimePTPass::setScene(RenderContext* pRenderContext, const ref<Scene>& pScene)
{
    mTracer.pProgram = nullptr;
    mTracer.pBindingTable = nullptr;
    mTracer.pVars = nullptr;
    mFrameCount = 0;

    mpScene = pScene;
    if (!mpScene)
        return;

    if (mpScene->hasGeometryType(Scene::GeometryType::Custom))
        logWarning("RealtimePTPass: custom primitives are not supported.");

    createProgram();
}

void RealtimePTPass::createProgram()
{
    FALCOR_ASSERT(mpScene);

    const std::string integratorFile = kIntegratorShaders.at(mIntegrator);
    ProgramDesc desc;
    desc.addShaderModules(mpScene->getShaderModules());
    desc.addShaderLibrary(std::string(kShaderDir) + integratorFile);
    desc.setMaxPayloadSize(kMaxPayloadSizeBytes);
    desc.setMaxAttributeSize(mpScene->getRaytracingMaxAttributeSize());
    desc.setMaxTraceRecursionDepth(kMaxRecursionDepth);

    mTracer.pBindingTable = RtBindingTable::create(2, 2, mpScene->getGeometryCount());
    auto& sbt = mTracer.pBindingTable;
    sbt->setRayGen(desc.addRayGen("rayGen"));
    sbt->setMiss(0, desc.addMiss("scatterMiss"));
    sbt->setMiss(1, desc.addMiss("shadowMiss"));

    if (mpScene->hasGeometryType(Scene::GeometryType::TriangleMesh))
    {
        sbt->setHitGroup(
            0,
            mpScene->getGeometryIDs(Scene::GeometryType::TriangleMesh),
            desc.addHitGroup("scatterTriangleClosestHit", "scatterTriangleAnyHit")
        );

        sbt->setHitGroup(
            1,
            mpScene->getGeometryIDs(Scene::GeometryType::TriangleMesh),
            desc.addHitGroup("", "shadowTriangleAnyHit")
        );
    }

    mTracer.pProgram = Program::create(mpDevice, desc, mpScene->getSceneDefines());
    mTracer.pVars = nullptr;
}

void RealtimePTPass::prepareVars()
{
    FALCOR_ASSERT(mpScene);
    FALCOR_ASSERT(mTracer.pProgram);

    mTracer.pProgram->setTypeConformances(mpScene->getTypeConformances());

    mTracer.pVars = RtProgramVars::create(mpDevice, mTracer.pProgram, mTracer.pBindingTable);
}

void RealtimePTPass::execute(RenderContext* pRenderContext, const RenderData& renderData)
{
    auto& dict = renderData.getDictionary();
    if (mProgramDirty)
    {
        auto flags = dict.getValue(kRenderPassRefreshFlags, RenderPassRefreshFlags::None);
        dict[Falcor::kRenderPassRefreshFlags] = flags | Falcor::RenderPassRefreshFlags::RenderOptionsChanged;
    }

    ref<Texture> pOutputColor = renderData.getTexture("color");

    if (!mpScene)
    {
        if (pOutputColor)
            pRenderContext->clearTexture(pOutputColor.get(), float4(0.f));
        return;
    }

    if (is_set(mpScene->getUpdates(), Scene::UpdateFlags::RecompileNeeded))
        FALCOR_THROW("RealtimePTPass does not support scene changes that require shader recompilation.");

    if (mProgramDirty)
    {
        createProgram();
        mProgramDirty = false;
    }

    mTracer.pProgram->addDefine("USE_ENV_BACKGROUND", mpScene->useEnvBackground() ? "1" : "0");
    mTracer.pProgram->addDefine("USE_EMISSIVE_LIGHTS", mpScene->useEmissiveLights() ? "1" : "0");
    mTracer.pProgram->addDefines(getValidResourceDefines(kOutputChannels, renderData));

    if (!mTracer.pVars)
        prepareVars();
    FALCOR_ASSERT(mTracer.pVars);

    const uint2 targetDim = renderData.getDefaultTextureDims();
    FALCOR_ASSERT(targetDim.x > 0 && targetDim.y > 0);

    auto var = mTracer.pVars->getRootVar();
    var["CB"]["gFrameCount"] = mFrameCount;
    var["CB"]["gFrameDim"] = targetDim;
    var["gOutputColor"] = pOutputColor;

    mpScene->raytrace(pRenderContext, mTracer.pProgram.get(), mTracer.pVars, uint3(targetDim, 1));

    mFrameCount++;
}

void RealtimePTPass::renderUI(Gui::Widgets& widget)
{
    uint32_t integratorIndex = 0;
    Gui::DropdownList integrators;
    for (const auto& [name, file] : kIntegratorShaders)
    {
        if (name == mIntegrator)
            integratorIndex = static_cast<uint32_t>(integrators.size());
        integrators.push_back({static_cast<uint32_t>(integrators.size()), name});
    }

    if (widget.dropdown("Integrator", integrators, integratorIndex))
    {
        std::string newIntegrator;
        for (const auto& [name, file] : kIntegratorShaders)
        {
            if (integrators[integratorIndex].label == name)
                newIntegrator = name;
        }
        if (!newIntegrator.empty() && newIntegrator != mIntegrator)
        {
            mIntegrator = newIntegrator;
            mProgramDirty = true;
        }
    }
widget.tooltip("Select the RT shader library, corresponds to property 'integrator'.");

    widget.text(fmt::format("Frame count: {}", mFrameCount));
}

void RealtimePTPass::onHotReload(HotReloadFlags reloaded)
{
    if (is_set(reloaded, HotReloadFlags::Program))
    {
        mTracer.pProgram = nullptr;
        mTracer.pBindingTable = nullptr;
        mTracer.pVars = nullptr;
        mProgramDirty = true;
    }
}









