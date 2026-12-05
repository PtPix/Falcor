#include "DeferredLightingPass.h"
#include "Core/API/Formats.h"
#include "Core/Error.h"
#include "RenderGraph/RenderPassHelpers.h"
#include "RenderGraph/RenderPassReflection.h"

namespace
{
    const std::string kShaderFile = "RenderPasses/DeferredLighting/DeferredLighting.cs.slang";

    const std::string kInputDepth = "depth";
    const std::string kInputGBuffer0 = "gbuffer0";
    const std::string kInputGBuffer1 = "gbuffer1";
    const std::string kInputGBuffer2 = "gbuffer2";
    const std::string kInputGBuffer3 = "gbuffer3";

    const std::string kOutputColor = "color";

    const char kLightDirection[] = "lightDirection";
    const char kLightColor[] = "lightColor";
    const char kLightIntensity[] = "lightIntensity";

    const ChannelList kInputChannels = {
        // clang-format off
        { kInputDepth,    "gDepth",    "Device depth (D32)"                   },
        { kInputGBuffer0, "gGbuffer0", "Base color (linear) and AO"           },
        { kInputGBuffer1, "gGbuffer1", "Metallic, roughness, specular"        },
        { kInputGBuffer2, "gGbuffer2", "World-space shading normal"           },
        { kInputGBuffer3, "gGbuffer3", "Linear emissive color"                 },
        // clang-format on
    };

    constexpr uint32_t kThreadGroupSize = 8;
}

extern "C" FALCOR_API_EXPORT void registerPlugin(Falcor::PluginRegistry& registry)
{
    registry.registerClass<RenderPass, DeferredLightingPass>();
}

DeferredLightingPass::DeferredLightingPass(ref<Device> pDevice, const Properties& props) : RenderPass(pDevice)
{
    for (const auto& [key, value] : props)
    {
        if (key == kLightDirection) mLightingDirection = value;
        else if (key == kLightColor) mLightColor = value;
        else if (key == kLightIntensity) mLightIntensity = value; 
        else logWarning("Unknown property '{}' in DeferredLightingPass properties.", key);
    }
}

RenderPassReflection DeferredLightingPass::reflect(const CompileData& compileData)
{
    RenderPassReflection reflector;

    addRenderPassInputs(reflector, kInputChannels, ResourceBindFlags::ShaderResource);

    reflector.addOutput(kOutputColor, "Shaded HDR color")
        .texture2D()
        .format(ResourceFormat::RGBA16Float)
        .bindFlags(ResourceBindFlags::UnorderedAccess | ResourceBindFlags::ShaderResource);

    return reflector;
}

void DeferredLightingPass::execute(RenderContext* pRenderContext, const RenderData& renderData)
{
    const auto pOutput = renderData.getTexture(kOutputColor);
    FALCOR_CHECK(pOutput, "DeferredLightingPass: Missing output '{}'.", kOutputColor);

    const uint2 frameDim = { pOutput->getWidth(), pOutput->getHeight() };
    if (frameDim.x == 0 || frameDim.y == 0)
    {
        return;
    }

    if (!mpProgram)
    {
        createProgram();
    }

    auto rootVar = mpVars->getRootVar();

    for (const auto& channel : kInputChannels)
    {
        const auto pTexture = renderData.getTexture(channel.name);
        FALCOR_CHECK(pTexture, "DeferredLightingPass: Missing input '{}'.", channel.name);
        rootVar[channel.texname] = pTexture;
    }
    rootVar["gColor"] = pOutput;

    updateShaderParams(rootVar["gDeferredLighting"], frameDim);

    pRenderContext->dispatch(mpState.get(), mpVars.get(), { div_round_up(frameDim.x, kThreadGroupSize), div_round_up(frameDim.y, kThreadGroupSize), 1u });
}

void DeferredLightingPass::renderUI(Gui::Widgets& widget)
{
    if (auto group = widget.group("Directional Light"))
    {
        group.direction("Direction", mLightingDirection);
        group.rgbColor("Color", mLightColor);
        group.var("Intensity", mLightIntensity, 0.0f, 100.0f, 0.01f);
    }
}

void DeferredLightingPass::setScene(RenderContext* pRenderContext, const ref<Scene>& pScene)
{
    mpScene = pScene;
}

void DeferredLightingPass::onHotReload(HotReloadFlags reloaded)
{
    mpProgram = nullptr;
    mpVars = nullptr;
    mpState = nullptr;
}

void DeferredLightingPass::createProgram()
{
    ProgramDesc desc;
    desc.addShaderLibrary(kShaderFile).csEntry("main");

    mpProgram = Program::create(mpDevice, desc, DefineList());
    mpVars = ProgramVars::create(mpDevice, mpProgram.get());
    mpState = ComputeState::create(mpDevice);
    mpState->setProgram(mpProgram);
}

void DeferredLightingPass::updateShaderParams(ShaderVar cb, const uint2& frameDim)
{
    cb["lightDirection"] = mLightingDirection;
    cb["lightColor"] = mLightColor;
    cb["lightIntensity"] = mLightIntensity;
    cb["frameDim"] = frameDim;

    if (mpScene && mpScene->getCamera())
    {
        const CameraData& cameraData = mpScene->getCamera()->getData();
        cb["invViewProj"] = cameraData.invViewProj;
        cb["cameraPosW"] = cameraData.posW;
    }
}





