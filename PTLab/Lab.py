"""Open this file in Mogwai or launch Start.cmd. Keep the light and color experiments independent."""
import os
from pathlib import Path
from falcor import *

PRESETS = {
    "Uniform":   dict(direct="Uniform",         temporal="Off", filter=False),
    "RIS":       dict(direct="RIS",             temporal="Off", filter=False),
    "Temporal":  dict(direct="ReSTIR DI (T)",   temporal="Off", filter=False),
    "Spatial":   dict(direct="ReSTIR DI (T+S)", temporal="Off", filter=False),
    "Live":      dict(direct="ReSTIR DI (T+S)", temporal="Reprojected EMA", filter=True),
    "Reference": dict(direct="Uniform",         temporal="Progressive", filter=False),
}
ALL_PRESETS = [*PRESETS, "ReSTIRPT", "AreaReSTIR"]


def build_graph(preset):
    graph = RenderGraph("PTLab - " + preset)
    graph.create_pass("Visibility", "VBufferRT", {"samplePattern": "Center", "sampleCount": 1, "useAlphaTest": True})
    if preset in PRESETS:
        graph.create_pass("Trace", "PTLab", PRESETS[preset])
        color = "Trace.color"
    else:
        # Independent Falcor implementations, sharing just the camera and display.
        graph.create_pass("Trace", "PathTracer", {
            "tracePassMode": "MinimalPayload", "samplesPerPixel": 1, "useReSTIRPT": True,
            "emissiveSampler": "Power", "maxSurfaceBounces": 2,
            "reSTIRPathTracingOptions": {"useAreaReservoirs": preset == "AreaReSTIR"},
        })
        graph.create_pass("Average", "AccumulatePass", {"enabled": True, "precisionMode": "Single"})
        graph.add_edge("Trace.color", "Average.input")
        color = "Average.output"

    for pin in ("vbuffer", "viewW", "mvec"):
        graph.add_edge("Visibility." + pin, "Trace." + pin)
    graph.create_pass("Display", "ToneMapper", {
        "autoExposure": False, "exposureCompensation": 0.0, "outputFormat": "RGBA8UnormSrgb",
    })
    graph.add_edge(color, "Display.src")
    graph.mark_output("Display.dst")
    return graph


def launch(renderer, preset, scene, compare=False):
    name = next((s for s in ALL_PRESETS if s.lower() == preset.lower()), None)
    if not name:
        raise ValueError(f"Unknown PTLab preset {preset!r}. Choose from {ALL_PRESETS}")
    graphs = {s: build_graph(s) for s in (ALL_PRESETS if compare else [name])}
    for graph in graphs.values():
        renderer.addGraph(graph)
    renderer.setActiveGraph(graphs[name])
    renderer.loadScene(str(scene))
    return graphs[name]


if "m" in globals():
    lab = launch(m, os.getenv("PTLAB_PRESET", "Live"),
                 os.getenv("PTLAB_SCENE", Path(__file__).parent / "scenes/Studio.pyscene"),
                 os.getenv("PTLAB_COMPARE") == "1")
