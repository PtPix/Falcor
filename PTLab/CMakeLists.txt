add_plugin(PTLab)

# Development mode discovers the source files directly. GLOB also packages new
# variants when building the standalone shader tree.
file(GLOB_RECURSE lab_shaders CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    "algorithms/*.slang" "algorithms/*.slangh" "interfaces/*.slangh"
    "falcor/*.slang" "falcor/*.slangh"
)

target_sources(PTLab PRIVATE
    falcor/Algorithms.cpp
    falcor/Algorithms.h
    falcor/Experiment.cpp
    falcor/Experiment.h
    falcor/LabPass.cpp
    falcor/LabPass.h
    ${lab_shaders}
)

target_copy_shaders(PTLab PTLab)
target_source_group(PTLab "PTLab")
