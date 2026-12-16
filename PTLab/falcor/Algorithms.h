#pragma once
#include "Falcor.h"
#include "Utils/Properties.h"
#include <map>

namespace ptlab
{
using namespace Falcor;
namespace fs = std::filesystem;

struct Slot
{
    const char* key;
    const char* label;
    const char* initial;
    bool resolve;
};

inline constexpr Slot kSlots[] = {
    {"integrator", "Integrator", "PathTracing", false},
    {"sampling", "Light draws", "Stratified", false},
    {"target", "Target", "Luminance", false},
    {"resampling", "Resampling", "Spatial", false},
    {"temporal", "Color history", "EMA", true},
    {"denoising", "Denoising", "Bilateral", true},
};

struct Parameter
{
    std::string name;
    float initial, low, high;
};

struct Algorithm
{
    std::vector<Parameter> parameters;
    bool resetOnCameraMove = false;
};

struct Variant
{
    std::map<std::string, std::string> selected;
    std::map<std::string, float> parameters;
    uint32_t candidates = 8;
    uint32_t bounces = 2;
    bool importance = true;

    Variant();
    Properties serialize() const;
    std::string key(bool resolve) const;
};

struct Algorithms
{
    fs::path root = (isDevelopmentMode() ? getProjectDirectory() : getRuntimeDirectory() / "shaders") / "PTLab";
    using Choices = std::map<std::string, Algorithm>;
    std::map<std::string, Choices> groups;

    void scan();
    void apply(Variant& variant, const Properties& props) const;
    bool resetOnCameraMove(const Variant& variant) const;
    bool draw(Gui::Widgets& ui, Variant& variant) const;
    ProgramDesc::ShaderModule compose(const Variant& variant, bool resolve) const;
    void bind(const Variant& variant, bool resolve, ShaderVar rootVar) const;
};
} // namespace ptlab
