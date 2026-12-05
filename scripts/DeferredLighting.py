from falcor import *


def render_graph_DeferredLighting():
    g = RenderGraph("DeferredLighting")

    g.addPass(createPass("RasterGBuffer"), "GBuffer")
    g.addPass(createPass("DeferredLightingPass"), "Lighting")

    # Pin names are case-sensitive and must match both passes' reflect().
    g.addEdge("GBuffer.Depth", "Lighting.depth")
    g.addEdge("GBuffer.GBuffer0", "Lighting.gbuffer0")
    g.addEdge("GBuffer.GBuffer1", "Lighting.gbuffer1")
    g.addEdge("GBuffer.GBuffer2", "Lighting.gbuffer2")
    g.addEdge("GBuffer.GBuffer3", "Lighting.gbuffer3")

    g.markOutput("Lighting.color")

    return g


DeferredLighting = render_graph_DeferredLighting()
try:
    m.addGraph(DeferredLighting)
except NameError:
    None