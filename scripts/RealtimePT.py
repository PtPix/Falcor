from falcor import *

def render_graph_RealtimePT():
    g = RenderGraph("RealtimePT")
    RealtimePTPass = createPass("RealtimePTPass", {'integrator': 'Naive'})
    g.addPass(RealtimePTPass, "RealtimePTPass")
    AccumulatePass = createPass("AccumulatePass", {'enabled': True, 'precisionMode': 'Single'})
    g.addPass(AccumulatePass, "AccumulatePass")
    ToneMapper = createPass("ToneMapper", {'autoExposure': False, 'exposureCompensation': 0.0})
    g.addPass(ToneMapper, "ToneMapper")
    g.addEdge("RealtimePTPass.color", "AccumulatePass.input")
    g.addEdge("AccumulatePass.output", "ToneMapper.src")
    g.markOutput("ToneMapper.dst")
    return g

RealtimePT = render_graph_RealtimePT()
try: m.addGraph(RealtimePT)
except NameError: None