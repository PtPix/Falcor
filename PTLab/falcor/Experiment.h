#pragma once
#include "Algorithms.h"

namespace ptlab
{
// A and B use the same scene, visibility buffer and sequence index.
struct Experiment
{
    Variant left, right;
    uint32_t seed = 0;
    bool compare = false;
    float split = 0.5f;
    bool difference = false;
    float gain = 4.f;
    uint32_t view = 0;

    Properties serialize(bool legacy = false) const;
    void apply(const Algorithms& algorithms, const Properties& props);
    bool draw(Gui::Widgets& ui, const Algorithms& algorithms);
};

struct Presets
{
    fs::path directory;
    Gui::DropdownList names;
    uint32_t index = 0;
    std::string name;

    void refresh();
    void save(const Experiment& experiment, const std::string& filename);
    Experiment load(const Algorithms& algorithms, const std::string& filename) const;
};
} // namespace ptlab
