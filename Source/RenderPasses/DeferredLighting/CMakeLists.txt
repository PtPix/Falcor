add_plugin(DeferredLighting)

target_sources(
    DeferredLighting PRIVATE
    DeferredLightingPass.cpp
    DeferredLightingPass.h
    DeferredLighting.cs.slang
)

target_copy_shaders(DeferredLighting RenderPasses/DeferredLighting)

target_source_group(DeferredLighting "RenderPasses")
