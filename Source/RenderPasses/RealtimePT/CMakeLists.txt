add_plugin(RealtimePT)

target_sources(RealtimePT PRIVATE
    RealtimePTPass.cpp
    RealtimePTPass.h
    PTIntegratorNaive.rt.slang
    PTPayload.slangh
    PTCommon.slangh
)

target_copy_shaders(RealtimePT RenderPasses/RealtimePT)

target_source_group(RealtimePT "RenderPasses")