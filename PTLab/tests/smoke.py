"""Run with Start.cmd -Test inside Mogwai's embedded Python."""
from pathlib import Path
import os
import runpy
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
exit()
