"""Run with Start.cmd -Test inside Mogwai's embedded Python."""
from pathlib import Path
import os
import runpy
import tempfile
import uuid
from falcor import *

root = Path(__file__).resolve().parents[1]
api = runpy.run_path(str(root / "Lab.py"), init_globals={"m": m})
graph = api["lab"]
out = Path(os.getenv("PTLAB_OUTPUT", root.parent / "build/ptlab"))
out.mkdir(parents=True, exist_ok=True)
m.frameCapture.outputDir = str(out)
m.ui = False
m.clock.pause()
m.clock.frame = 0


def capture(name, frames=1):
    for _ in range(frames):
        renderFrame()
    m.frameCapture.baseFilename = name
    m.frameCapture.capture()


def compare_variants(trace):
    # Both lanes execute the same shader with exactly the same sequence.
    side = dict(integrator="DirectOnly", sampling="Uniform", target="MaxChannel",
                resampling="Spatial", temporal="Adaptive", denoising="Bilateral",
                parameters={"spatialRadius": 2.0, "responsiveness": 0.25, "normalPower": 32.0})
    trace.set_properties(dict(compare=True, difference=True, left=side, right=side,
                              seed=71, view="Beauty", split=0.375))
    capture("Identical", 8)
    trace.set_properties({"right": {"parameters": {"spatialRadius": 10.0}}})
    capture("Radius", 8)
    trace.set_properties({"right": {"resampling": "Uniform", "temporal": "Off", "denoising": "Off"}})
    capture("Different", 8)

    # Exercise the same serializer and loader as the GUI, outside the user's preset folder.
    name = "Smoke" + uuid.uuid4().hex
    trace.set_properties({"savePreset": name})
    path = Path(os.environ["PTLAB_EXPERIMENT_DIR"]) / (name + ".json")
    try:
        previous = trace.properties
        trace.set_properties({"seed": 0, "compare": False, "left": {"sampling": "Stratified"}})
        trace.set_properties({"loadPreset": name})
        assert trace.properties == previous
        capture("Restored", 8)
    finally:
        path.unlink(missing_ok=True)

    # Drop a new file in the live directory after startup, then rescan without rebuilding.
    with tempfile.NamedTemporaryFile(mode="w", prefix="Smoke", suffix=".slang", delete=False,
                                     dir=root / "algorithms/temporal") as f:
        file = Path(f.name)
        f.write("// @param testScale 1 0 2\n"
                "float4 resolveColor(uint2 pixel, float3 current) { return float4(current * testScale, 1.f); }\n")
    try:
        custom = dict(temporal=file.stem, denoising="Off", resampling="RIS")
        trace.set_properties(dict(rescan=True, left=custom, right=custom, difference=False, split=0.5))
        assert trace.properties["right"]["parameters"]["testScale"] == 1.0
        trace.set_properties({"left": {"parameters": {"testScale": 0.0}}})
        capture("Custom", 3)
    finally:
        file.unlink(missing_ok=True)
    trace.set_properties({"rescan": True})
    assert trace.properties["left"]["temporal"] == "EMA"


capture("Preview", 32)
if os.getenv("PTLAB_COMPARE") == "1":
    for name in api["ALL_PRESETS"]:
        m.setActiveGraph(m.getGraph("PTLab - " + name))
        capture("Graph-" + name, 8)
    m.setActiveGraph(graph)

if graph.name == "PTLab - Live":
    trace = graph["Trace"]
    for name, props in api["PRESETS"].items():
        trace.set_properties(props)
        assert trace.properties["direct"] == props["direct"]
        capture(name, 8)

    trace.set_properties(dict(api["PRESETS"]["RIS"], candidates=1))
    capture("SingleRIS", 8)
    trace.set_properties(dict(api["PRESETS"]["Live"], view="History valid", candidates=8))
    capture("Reset")
    capture("Static")
    if os.getenv("PTLAB_COMPARE") == "1":
        m.setActiveGraph(m.getGraph("PTLab - RIS"))
        m.scene.camera.position = m.scene.camera.position + float3(0.1, 0, 0)
        renderFrame()
        renderFrame()
        m.setActiveGraph(graph)
        capture("Resume")
        renderFrame()
    m.scene.camera.position = m.scene.camera.position + float3(0.2, 0, 0)
    capture("Pan")
    trace.set_properties({"temporal": "Progressive"})
    for _ in range(3):
        renderFrame()
    m.scene.camera.position = m.scene.camera.position - float3(0.2, 0, 0)
    capture("MovedProgressive")
    renderFrame()
    m.resizeFrameBuffer(257, 145)
    capture("Resize")
    trace.set_properties({"view": "Raw | Beauty", "bounces": 0, "stratified": False})
    capture("Split", 4)
    if "PTLAB_EXPERIMENT_DIR" in os.environ:
        compare_variants(trace)
exit()
