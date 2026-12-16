#include "Experiment.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>

namespace ptlab
{
namespace
{
const Gui::DropdownList kViews = {{0, "Beauty"}, {1, "Raw"}, {2, "Raw | Beauty"}, {3, "Normal"}, {4, "Light ID"}, {5, "History valid"}};

// Retain the original flat Python pass properties for existing graphs.
std::string legacyDirect(const std::string& id)
{
    if (id == "Spatial") return "ReSTIR DI (T+S)";
    if (id == "Temporal") return "ReSTIR DI (T)";
    return id;
}

Properties legacySettings(const Properties& p)
{
    Properties patch;
    if (p.has("direct"))
    {
        auto id = p.get<std::string>("direct");
        if (id == "ReSTIR DI (T+S)") id = "Spatial";
        if (id == "ReSTIR DI (T)") id = "Temporal";
        patch["resampling"] = id;
    }
    if (p.has("temporal"))
    {
        auto id = p.get<std::string>("temporal");
        patch["temporal"] = id == "Reprojected EMA" ? "EMA" : id;
    }
    if (p.has("stratified")) patch["sampling"] = p.get<bool>("stratified") ? "Stratified" : "Uniform";
    if (p.has("filter")) patch["denoising"] = p.get<bool>("filter") ? "Bilateral" : "Off";
    if (p.has("importance")) patch["importance"] = p.get<bool>("importance");
    if (p.has("candidates")) patch["candidates"] = p.get<uint32_t>("candidates");
    if (p.has("bounces")) patch["bounces"] = p.get<uint32_t>("bounces");
    return patch;
}

void checkName(const std::string& name)
{
    constexpr auto digits = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
    FALCOR_CHECK(!name.empty() && name.size() <= 80 && name.find_first_not_of(digits) == std::string::npos,
                 "Use 1-80 letters, numbers, dashes or underscores for the preset name.");
}
} // namespace

Properties Experiment::serialize(bool legacy) const
{
    Properties p;
    p["left"] = left.serialize();
    p["right"] = right.serialize();
    p["seed"] = seed;
    p["compare"] = compare;
    p["split"] = split;
    p["difference"] = difference;
    p["gain"] = gain;
    p["view"] = kViews.at(view).label;
    if (legacy)
    {
        p["direct"] = legacyDirect(left.selected.at("resampling"));
        auto& temporal = left.selected.at("temporal");
        p["temporal"] = temporal == "EMA" ? "Reprojected EMA" : temporal;
        p["filter"] = left.selected.at("denoising") != "Off";
        p["stratified"] = left.selected.at("sampling") == "Stratified";
        p["importance"] = left.importance;
        p["bounces"] = left.bounces;
        p["candidates"] = left.candidates;
    }
    return p;
}

void Experiment::apply(const Algorithms& algorithms, const Properties& props)
{
    const auto known = serialize(true);
    for (const auto& [key, value] : props)
        FALCOR_CHECK(known.has(key) || key == "savePreset" || key == "loadPreset" || key == "rescan",
                     "Unknown PTLab property '{}'", key);
    algorithms.apply(left, props.has("left") ? props.get<Properties>("left") : legacySettings(props));
    algorithms.apply(right, props.get("right", Properties()));
    seed = props.get("seed", seed);
    compare = props.get("compare", compare);
    split = std::clamp(props.get("split", split), 0.f, 1.f);
    difference = props.get("difference", difference);
    gain = std::clamp(props.get("gain", gain), 0.f, 64.f);
    const auto label = props.get("view", kViews.at(view).label);
    auto it = std::find_if(kViews.begin(), kViews.end(), [&](const auto& item) { return item.label == label; });
    FALCOR_CHECK(it != kViews.end(), "Unknown PTLab view '{}'", label);
    view = it->value;
}

bool Experiment::draw(Gui::Widgets& ui, const Algorithms& algorithms)
{
    bool changed = ui.checkbox("Compare A / B", compare);
    if (compare)
    {
        ui.checkbox("Absolute difference", difference);
        if (difference)
            ui.slider("Gain", gain, 0.f, 64.f);
        else
            ui.slider("A | B", split, 0.f, 1.f);
        if (ui.button("Copy A to B"))
        {
            right = left;
            changed = true;
        }
        if (ui.button("Swap", true))
        {
            std::swap(left, right);
            changed = true;
        }
    }
    ui.dropdown("View", kViews, view);
    changed |= ui.var("Shared seed", seed, 0u, 0x7fffffffu);
    if (auto group = ui.group("A - Left", true))
        changed |= algorithms.draw(group, left);
    if (compare)
        if (auto group = ui.group("B - Right", true))
            changed |= algorithms.draw(group, right);
    return changed;
}

void Presets::refresh()
{
    names.clear();
    index = 0;
    if (!fs::is_directory(directory))
        return;
    std::vector<std::string> files;
    for (auto& entry : fs::directory_iterator(directory))
        if (entry.is_regular_file() && entry.path().extension() == ".json")
            files.push_back(entry.path().stem().string());
    std::sort(files.begin(), files.end());
    for (auto& id : files)
        names.push_back({uint32_t(names.size()), id});
}

void Presets::save(const Experiment& experiment, const std::string& filename)
{
    checkName(filename);
    fs::create_directories(directory);
    auto path = directory / (filename + ".json");
    FALCOR_CHECK(!fs::exists(path), "Preset '{}' exists. Pick a new name.", filename);
    std::ofstream stream(path);
    stream << experiment.serialize().dump(2) << '\n';
    stream.close();
    FALCOR_CHECK(stream.good(), "Cannot write {}", path);
    refresh();
    for (auto& entry : names)
        if (entry.label == filename)
            index = entry.value;
}

Experiment Presets::load(const Algorithms& algorithms, const std::string& filename) const
{
    checkName(filename);
    auto json = Properties::json::parse(readFile(directory / (filename + ".json")));
    FALCOR_CHECK(json.is_object(), "Bad PTLab preset '{}'", filename);
    Experiment result;
    result.apply(algorithms, Properties(json));
    return result;
}
} // namespace ptlab
