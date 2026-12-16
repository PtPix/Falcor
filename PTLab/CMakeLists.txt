add_plugin(PTLab)

target_sources(PTLab PRIVATE
    falcor/LabPass.cpp
    falcor/LabPass.h
    falcor/Trace.rt.slang
    falcor/Resolve.cs.slang
    falcor/Scene.slangh
    algorithms/Path.slangh
    algorithms/Sampling.slangh
    algorithms/Direct.slangh
    algorithms/Reservoir.slangh
    algorithms/Reprojection.slangh
    algorithms/Filter.slangh
    algorithms/Temporal.slangh
)

target_copy_shaders(PTLab PTLab)
target_source_group(PTLab "PTLab")
