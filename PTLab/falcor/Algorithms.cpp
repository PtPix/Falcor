#include "Algorithms.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace ptlab
{
namespace
{
bool identifier(const std::string& text)
{
    constexpr auto first = "_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    return !text.empty() && text.find_first_of(first) == 0 &&
           text.find_first_not_of(std::string(first) + "0123456789") == std::string::npos;
}

Algorithm readAlgorithm(const fs::path& file)
{
    Algorithm result;
    std::istringstream source(readFile(file));
    std::string line;
    while (std::getline(source, line))
    {
        line.erase(line.find_last_not_of(" \t\r") + 1);
        if (line == "// @resetOnCameraMove")
            result.resetOnCameraMove = true;
        if (line.rfind("// @param ", 0) != 0)
            continue;
        std::istringstream fields(line.substr(10));
        Parameter p;
        std::string extra;
        if (!(fields >> p.name >> p.initial >> p.low >> p.high) || fields >> extra || !identifier(p.name) ||
            !(p.low < p.high && p.initial >= p.low && p.initial <= p.high))
            FALCOR_THROW("Invalid parameter in {}. Expected // @param name default min max", file);
        for (const auto& existing : result.parameters)
            FALCOR_CHECK(p.name != existing.name, "Duplicate parameter '{}' in {}", p.name, file);
        result.parameters.push_back(p);
    }
    return result;
}
} // namespace

Variant::Variant()
{
    for (auto& slot : kSlots)
        selected[slot.key] = slot.initial;
}

Properties Variant::serialize() const
{
    Properties p;
    for (const auto& [name, value] : selected)
        p[name] = value;
    p["candidates"] = candidates;
    p["bounces"] = bounces;
    p["importance"] = importance;
    Properties values;
    for (const auto& [name, value] : parameters)
        values[name] = value;
    p["parameters"] = values;
    return p;
}

std::string Variant::key(bool resolve) const
{
    std::string key;
    for (auto& slot : kSlots)
        if (slot.resolve == resolve)
            key += selected.at(slot.key) + "/";
    return key;
}

void Algorithms::scan()
{
    decltype(groups) discovered;
    for (auto& slot : kSlots)
    {
        auto& choices = discovered[slot.key];
        for (const auto& file : fs::directory_iterator(root / "algorithms" / slot.key))
        {
            if (!file.is_regular_file() || file.path().extension() != ".slang")
                continue;
            auto id = file.path().stem().string();
            if (!identifier(id))
            {
                logWarning("Ignoring {}. Use an ASCII identifier as the algorithm name.", file.path());
                continue;
            }
            try
            {
                choices.emplace(id, readAlgorithm(file.path()));
            }
            catch (const std::exception& e)
            {
                // An unfinished experiment should not block the other algorithms.
                logWarning("PTLab: ignoring {}. {}", file.path(), e.what());
            }
        }
        FALCOR_CHECK(choices.count(slot.initial), "Missing PTLab default {}/{}.slang", slot.key, slot.initial);
    }
    groups = std::move(discovered);
}

void Algorithms::apply(Variant& v, const Properties& p) const
{
    for (const auto& [key, value] : p)
        FALCOR_CHECK(groups.count(key) || key == "parameters" || key == "candidates" || key == "bounces" || key == "importance",
                     "Unknown PTLab setting '{}'", key);

    v.candidates = std::clamp(p.get("candidates", v.candidates), 1u, 32u);
    v.bounces = std::min(p.get("bounces", v.bounces), 8u);
    v.importance = p.get("importance", v.importance);
    auto overrides = p.get("parameters", Properties());
    std::map<std::string, float> active;
    for (auto& slot : kSlots)
    {
        auto& current = v.selected.at(slot.key);
        auto id = p.get(slot.key, current);
        const auto& choices = groups.at(slot.key);
        FALCOR_CHECK(choices.count(id), "No PTLab algorithm {}/{}.slang", slot.key, id);
        for (auto& param : choices.at(id).parameters)
        {
            const auto& name = param.name;
            FALCOR_CHECK(!active.count(name), "Duplicate PTLab parameter '{}'. Use a distinct name in each selected file.", name);
            float previous = current == id && v.parameters.count(name) ? v.parameters.at(name) : param.initial;
            float value = overrides.get(name, previous);
            FALCOR_CHECK(std::isfinite(value), "Non-finite PTLab parameter '{}'", name);
            active[name] = std::clamp(value, param.low, param.high);
        }
        current = id;
    }
    for (const auto& [key, value] : overrides)
        FALCOR_CHECK(active.count(key), "Unknown PTLab parameter '{}'", key);
    v.parameters = std::move(active);
}

bool Algorithms::resetOnCameraMove(const Variant& v) const
{
    for (auto& slot : kSlots)
        if (groups.at(slot.key).at(v.selected.at(slot.key)).resetOnCameraMove)
            return true;
    return false;
}

bool Algorithms::draw(Gui::Widgets& ui, Variant& v) const
{
    bool dirty = false;
    for (auto& slot : kSlots)
    {
        const auto& choices = groups.at(slot.key);
        Gui::DropdownList menu;
        uint32_t index = 0;
        for (const auto& [name, algorithm] : choices)
        {
            auto i = uint32_t(menu.size());
            if (v.selected.at(slot.key) == name)
                index = i;
            menu.push_back({i, name});
        }
        if (ui.dropdown(slot.label, menu, index))
        {
            Variant next = v;
            Properties change;
            change[slot.key] = menu[index].label;
            apply(next, change);
            v = std::move(next);
            dirty = true;
        }
        for (auto& param : choices.at(v.selected.at(slot.key)).parameters)
            dirty |= ui.slider(param.name.c_str(), v.parameters.at(param.name), param.low, param.high);
    }
    dirty |= ui.var("Candidates", v.candidates, 1u, 32u);
    dirty |= ui.var("Bounces", v.bounces, 0u, 8u);
    dirty |= ui.checkbox("BSDF importance", v.importance);
    return dirty;
}

// Each dispatch compiles only the selected files. The virtual source path keeps
// relative includes and compiler diagnostics anchored in the actual source tree.
ProgramDesc::ShaderModule Algorithms::compose(const Variant& v, bool resolve) const
{
    const auto file = root / "falcor" / (resolve ? "Resolve.cs.slang" : "Trace.rt.slang");
    std::string source = readFile(file);
    std::string fields;
    for (auto& slot : kSlots)
    {
        if (slot.resolve != resolve)
            continue;
        const auto& id = v.selected.at(slot.key);
        auto token = std::string("@") + slot.key;
        auto position = source.find(token);
        FALCOR_CHECK(position != std::string::npos, "Missing shader slot {} in {}", token, file);
        source.replace(position, token.size(), id);
        for (auto& param : groups.at(slot.key).at(id).parameters)
            fields += "    float " + param.name + ";\n";
    }
    if (!fields.empty())
        source = "cbuffer AlgorithmParams\n{\n" + fields + "}\n" + source;
    return ProgramDesc::ShaderModule::fromString(std::move(source), file);
}

void Algorithms::bind(const Variant& v, bool resolve, ShaderVar rootVar) const
{
    for (auto& slot : kSlots)
        if (slot.resolve == resolve)
            for (auto& param : groups.at(slot.key).at(v.selected.at(slot.key)).parameters)
                rootVar["AlgorithmParams"][param.name] = v.parameters.at(param.name);
}
} // namespace ptlab
