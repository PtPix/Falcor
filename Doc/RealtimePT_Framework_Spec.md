# Realtime PT 框架交接规格书

本文档用于移交给其他 agent 逐步产出代码。接手方必须遵守第 0 节的协作规则和第 6 节的 API 事实表。

---

## 0. 给接手 agent 的协作规则（强制）

1. **只输出代码，不修改工作区**。禁止使用任何写文件 / 编辑文件工具。所有代码以文本形式输出，由用户手工粘贴实现。
2. **一次只做一个 Step**。用户说"做 Step N"时，只输出该 Step 的全部内容；不要提前输出后续 Step 的代码。
3. **输出格式**：每个文件按 `### 文件路径` + 完整文件内容（含所有 import / include，不用省略号）给出，代码块后逐段说明"这段为什么这么写"。
4. **不许编造 API**。所有 Falcor 符号必须能在本仓库中查到（见第 6 节）。不确定的符号先说明不确定，不要臆造。
5. **不许改用户已有代码**。`DeferredLighting`、`RasterGBuffer` 等已有 pass 视为只读参考，新代码全部放在新目录。
6. **提交前自查清单**（每步末尾附上）：语法完整、每个 slange entry point 都在 host 侧注册、payload 大小与结构体一致、递归深度与是否在 CH 中 TraceRay 一致。

---

## 1. 目标与边界

目标：在 Falcor 中实现一条完整的、硬件光追管线的 Realtime PT（不用 inline ray query），并把算法按"可替换切面"拆开，使得在 Mogwai 节点图里可以自由替换积分器 / 降噪 / 累积，且宿主 C++ 不需要改动。

非目标：不做 SBT 多材质分支的极致优化，不做 meld、不做 GAS 重排，不做多 GPU。

---

## 2. 目录与文件清单

全部新建，放在 `Source/RenderPasses/RealtimePT/`：

| 文件 | 作用 | 是否可替换 |
|---|---|---|
| `PTPayload.slangh` | payload 结构 + 跨 pass 传输的 GuideBuffers 约定 | 稳定层，不替换 |
| `PTCommon.slangh` | 采样工具、背景辐射、着色数据加载、光源采样 | 稳定层，函数级可换 |
| `PTIntegratorNaive.rt.slang` | 最简积分器（主射线 + 自发光 + 环境） | 可整体替换 |
| `PTIntegratorNEE.rt.slang` | 加 NEE 与遮挡射线的积分器 | 可整体替换 |
| `PTDenoiseGuide.cs.slang` | 由 WorldPosition / WorldNormal 反算 PositionNormalFwidth、LinearZ 导数 | 稳定层 |
| `RealtimePTPass.h` / `.cpp` | 宿主类：SBT 构造、变体选择、8 路输出绑定 | 稳定层 |
| `CMakeLists.txt` | 插件注册与 shader 拷贝 | 稳定层 |
| `scripts/RealtimePT.py` | RenderGraph 脚本 | 可替换 |

---

## 3. 数据契约（pin 表）

输出 pin 名必须与 `SVGFPass` 的输入 pin 名逐字符一致，否则连不上。已核实 `SVGFPass.cpp:143-150` 的输入名为：

| RealtimePTPass 输出 pin | 格式 | optional | SVGFPass 对应输入 |
|---|---|---|---|
| `color` | RGBA32Float | 否 | `Color` |
| `albedo` | RGBA8Unorm | 是 | `Albedo` |
| `emission` | RGBA16Float | 是 | `Emission` |
| `worldPosition` | RGBA32Float | 是 | `WorldPosition` |
| `worldNormal` | RGBA16Float | 是 | `WorldNormal` |
| `positionNormalFwidth` | RG32Float | 是 | `PositionNormalFwidth` |
| `linearZ` | RG32Float | 是 | `LinearZ` |
| `motionVec` | RG32Float | 是 | `MotionVec` |

`positionNormalFwidth` 的两分量含义（依据 `SVGFReproject.ps.slang:86` 使用 `.y` 做法线 fwidth、`.x` 做位置 fwidth）：`.x = fwidth(posW)`，`.y = fwidth(normal)`。

`linearZ` 的两分量（依据 `SVGFPackLinearZAndNormal.ps.slang` 取 `gLinearZ[ipos].xy`、reproject 里 `depth.x` 做深度比较、`depth.y` 做深度导数比较）：`.x = 线性深度`，`.y = 线性深度的屏幕空间导数`。

**关键限制**：光追阶段 `ddx/ddy` 未定义（相邻像素的射线不连续），因此 `.x/.y` 的 fwidth 类分量无法在 closest hit 里算出来，必须由独立的 compute pass `PTDenoiseGuide` 从 `worldPosition` / `worldNormal` 反算。第一步实现里允许先填 0，此时 SVGF 能跑但边缘会偏糊。

---

## 4. 三层可替换架构

**第一层，节点层（Mogwai 图）**：替换单位是整个 pass。默认链路：

```plantuml
@startuml
rectangle "RealtimePTPass" as PT
rectangle "SVGFPass\n(可选)" as SVGF
rectangle "AccumulatePass" as ACC
rectangle "ToneMapper" as TM
PT --> SVGF : color + 5 路 guide
PT --> ACC : color(直连时)
SVGF --> ACC
ACC --> TM
@enduml
```

**第二层，Pass 内部（SBT 分工）**：一个 RT program 由多个 entry point 拼成，SBT 决定哪条射线走哪个 entry。固定骨架：

| SBT 位置 | entry point | 说明 |
|---|---|---|
| rayGen 0 | `rayGen` | 每像素入口，只调 `gScheduler.run(pixel)` |
| miss 0 | `scatterMiss` | 散射射线逃逸，返回环境辐射 |
| miss 1 | `shadowMiss` | 遮挡射线未命中，置 visible=true |
| hitGroup 0 | `scatterTriangleClosestHit` + `scatterTriangleAnyHit` | 表面着色 |
| hitGroup 1 | 空 CH + 同一个 `scatterTriangleAnyHit` | 只做 alpha 遮挡，不返回颜色 |

`hitGroup 1` 的 closest hit 传空字符串是合法写法（`Program.h:496` 的 `addHitGroup` 允许 `anyHit` 单独存在）。两个 hit group 共用同一个 anyHit 函数，因为 alphaTest 判定与射线类型无关。

**第三层，Shader 内（切面函数）**：积分器文件里必须保留以下三个独立函数，改算法只改函数体：

- `evalBackground(dir)`：环境/背景辐射。换 IBL、换解析天空盒只改这里。
- `evalDirectLighting(sd, mi, sg)`：直接光 + 遮挡射线。换 RIS / 光树 / MIS 只改这里。
- `writeGuideBuffers(sd, pixel)`：第一跳写引导缓冲。换降噪器的输入约定只改这里。

**切换积分器的方式**：宿主 property `integrator` 决定 RT 库文件名，构造 `ProgramDesc` 时 `addShaderLibrary(dir + integratorName)`。新增算法 = 新增一个 `.rt.slang` 文件 + 在 property 白名单里加一项，C++ 逻辑零改动。不要用 C++ enum 枚举积分器（官方 PathTracer 用 `TracePassMode` enum 是历史包袱，会导致每加一种算法都要改头文件）。

---

## 5. 分步实施计划

### Step 1：最小可跑骨架
目标：一张能被 ToneMapper 正确显示（有噪点但结构正确）的图。

产出：
- `PTPayload.slangh`：`PathPayload` 结构（origin/dir/radiance/throughput/pixel/depth/terminated）与 `ShadowPayload`。
- `PTCommon.slangh`：`evalBackground`、`loadShadingData(hit, rayOrigin, rayDir)`。
- `PTIntegratorNaive.rt.slang`：rayGen 发射一条主射线；scatterTriangleClosestHit 取 `mi.getProperties(sd).emission` 写进 payload；scatterMiss 写真背景；rayGen 写 `gOutputColor[pixel]`。
- `RealtimePTPass.h/.cpp`：reflect 只声明 `color` 一个必需输出；execute 里绑 cbuffer（`gFrameCount`、`gFrameDim`）、调 `mpScene->raytrace(...)`。
- `CMakeLists.txt`、`scripts/RealtimePT.py`。

验收：Mogwai 加载脚本出图；改相机画面跟随；不崩溃。

注意：本步 SBT 需要 2 miss + 2 hitGroup 的位置要提前留好（`RtBindingTable::create(2, 2, geometryCount)`），避免 Step 2 改宿主签名。

### Step 2：NEE 与遮挡射线
目标：方向光/解析光有正确阴影，噪点显著下降。

产出：`PTIntegratorNEE.rt.slang`（或改造 Naive），新增：
- `evalDirectLighting(sd, mi, sg)`：随机选一个解析光、`sampleLight`、`computeRayOrigin` 防自交、发遮挡射线、`mi.eval` 累加。
- `shadowTriangleAnyHit`：alphaTest 通过则 `IgnoreHit()`。
- `shadowMiss`：`visible = true`。
- host 侧 `desc.setMaxTraceRecursionDepth(2u)`（因为 CH 里要 TraceRay 发遮挡射线）。

**硬约束**：若坚持用 `TraceRay` 打遮挡射线，递归深度必须 ≥2；若想保持深度 1，必须改用 `Scene.RaytracingInline` 的 inline ray query（官方 PathTracer 就是深度 1 + inline shadow，`PathTracer.cpp:967`）。二者只能选一，不要混。

### Step 3：BSDF 采样与多 bounce（迭代式）
目标：真正的路径追踪，`gMaxBounces` 可调。

产出：
- `PTScheduler` struct，内含 `run(uint2 pixel)` 与完整 bounce 循环；rayGen 只 `gScheduler.run(DispatchRaysIndex().xy)`。
- `mi.sample(sd, sg, bsdfSample, kUseImportanceSampling)` 生成下一段射线，权重乘进 throughput，`rr` 可选。
- 注意 pathLength 递增与 `terminated` 语义要和官方一致（`TracePass.rt.slang`）。

**为什么循环放 rayGen**：让递归深度恒为 2（散射 + 遮挡），与 bounce 数解耦；若在 CH 里递归 TraceRay，深度就要随 gMaxBounces 涨，SBT 和 payload 都要重规划。这是后续接 wavefront 的前提。

### Step 4：引导缓冲
目标：输出能被降噪器消费的 5 路缓冲。

产出：`PTDenoiseGuide.cs.slang` + host 侧 `ComputePass`，输入 `worldPosition`/`worldNormal`，输出 `positionNormalFwidth`/`linearZ`。`writeGuideBuffers` 里只负责写第一跳的 albedo/normal/posW/motionVec。

验收：与降噪器直连时无 NaN，静止后累积收敛。

### Step 5：接降噪与脚本成型
产出：`scripts/RealtimePT.py`，链路 `RealtimePTPass -> SVGFPass -> AccumulatePass -> ToneMapper`，并在 UI 里暴露 `enableSVGF` 开关（关掉时直接连 AccumulatePass）。

### Step 6：payload 索引化
目标：把 payload 瘦成 `{uint stateIndex; uint flags;}`，全部路径状态外置到 `RWStructuredBuffer<PathState> gPathStates`，host 侧按 `width*height` 懒创建、每帧或 reset 时清空。

**为什么必须做**：官方完整 `PathState`（`PathState.slang:106`）含 `float4x4 imageXform`（64B）、GuideData、InteriorList、SampleGenerator、ReSTIR 数据，总量远超实际可用 payload；官方为此专门有 `TracePassMinimalPayload.rt.slang` 变体。若后续要加 Area ReSTIR 的 `imageXform`，payload 内联方案会直接崩。此步之后 payload 大小恒定，加算法不再动 SBT。

### Step 7：wavefront
产出：`GeneratePaths.cs.slang`（主射线入队）、`PTTraceRays.rt.slang`（只 trace 不 shade，SER 可选）、`PTShade.cs.slang`（着色并生成下一跳），加两个 work queue buffer（当前/下一跳）与 depth 循环由 host 驱动。

SER 开关：host 侧查设备能力后给 `ProgramDesc` 注入 define，shader 里用 `#if USE_SER` 切 `ReorderThread`，写法对齐 `TracePass.rt.slang:43-45`。

### Step 8：ReSTIR DI 初版
产出：独立 pass 文件（`RealtimePTReSTIRPass` 或新增 `PTResampling.cs.slang`），reservoir buffer 常驻显存（参考 `ReSTIRPT.slang:222` 的 `RWStructuredBuffer<PathReservoir>`），阶段为 initial / temporal / spatial / shade。此阶段不放进 RT 管线里，作为 compute pass 挂在 `RealtimePTPass` 与降噪之间。

---

## 6. 已核实的 API 事实表（写代码必须遵守）

宿主侧：

- `registerPlugin` + `registry.registerClass<RenderPass, X>()`。
- `RenderPass` 可 override：`reflect(const CompileData&)`、`execute(RenderContext*, const RenderData&)`、`setScene(RenderContext*, const ref<Scene>&)`、`renderUI(Gui::Widgets&)`、`onHotReload(HotReloadFlags)`、`getProperties()/setProperties()`（`RenderPass.h:169-240`）。
- RT 程序必须显式设置 `desc.setMaxPayloadSize(...)` 与 `desc.setMaxTraceRecursionDepth(...)`，否则 `Program::create` 抛异常（`Program.cpp:74-80`）。
- `ProgramDesc::addRayGen(name, typeConformances, suffix)`、`addMiss(...)`、`addHitGroup(closestHit, anyHit="", intersection="", typeConformances, suffix)`（`Program.h:445/467/496`）。
- `RtBindingTable::create(missCount, rayTypeCount, geometryCount)`；`setRayGen`、`setMiss(idx, id)`、`setHitGroup(rayType, geometryIDs, id)`（`RtBindingTable.h`）。
- `Scene::raytrace(pRenderContext, pProgram, pVars, uint3 targetDim)` 会自动绑定 `gScene` 参数块并写 `DxrPerFrame["rayTypeCount"]`（`Scene.cpp:415-435`），**不需要手绑 gScene，也不要重复绑定**。
- 通道声明辅助：`addRenderPassInputs/addRenderPassOutputs(reflector, channelList, bindFlags, dim)`，可选资源 define 用 `getValidResourceDefines(channels, renderData)`（`RenderPassHelpers.h:107/133/158`）。`ChannelDesc` 字段为 `name/texname/desc/optional/format`。
- 采样器：`SampleGenerator::create(mpDevice, SAMPLE_GENERATOR_UNIFORM)`，host 侧 `addDefines(mpSampleGenerator->getDefines())` + `bindShaderData(var)`（`SampleGenerator.h:61-73`）。

Shader 侧：

- 采样器构造：`SampleGenerator sg = SampleGenerator(pixel, gFrameCount);`（`UniformSampleGenerator.slang:55`），推进维度 `for (i < gPRNGDimension) sampleNext1D(sg);`。
- 材质：`gScene.materials.prepareShadingData(v, materialID, -rayDir)`、`getMaterialInstance(sd, ExplicitLodTextureSampler(0.f))`、`mi.sample/eval`、`mi.getProperties(sd).emission`、`sd.computeRayOrigin()`、`computeRayOrigin(sd.posW, n)`。
- 光源：`gScene.getLightCount()`、`gScene.getLight(i)`、`sampleLight(sd.posW, light, sg, ls)`、`ls.dir/ls.distance/ls.Li`。
- 加速结构：`gScene.rtAccel`；命中属性 `PrimitiveIndex()`、`getGeometryInstanceID()`、`WorldRayOrigin/Direction()`、`RayTMin/RayTCurrent()`、`IgnoreHit()`。
- 背景：`gScene.envMap.eval(dir)`。

payload 容量事实（纠正常见误传）：

- DXR 规范上限是 32KB，不是 128B。官方 `PathTracer` 用 160B，接 ReSTIR PT 时用 320B（`PathTracer.cpp:219`），`MinimalPathTracer` 用 72B。
- 128B 只是性能经验值（寄存器压力）。本管线建议主射线 payload ≤128B，索引化后固定 8B。

---

## 7. 常见坑

1. `texname` 与 shader 里声明必须逐字符一致，大小写不同即静默不绑定（此前 `gGbuffer` 问题即此类）。
2. `.slangh` 必须写进 `target_sources`，否则不会被拷到 `bin/*/shaders/RenderPasses/RealtimePT/`，导致 include 失败。
3. 在 RT pass 里临时切相机要在 execute 内成对调用 `mpScene->setCamera(...)` 并恢复，否则视口跳到光源视角（`Scene.cpp` 的 rasterize 内部读的是场景块自身的相机）。
4. 空 CH 的 hit group 只做遮挡，不要在里面写 `gOutputColor`。
5. `onHotReload` 里要重置 `pProgram`/`pBindingTable`/`pVars`，否则热重载后仍跑旧 shader。
6. 新增输出通道只改 `kOutputChannels` 一行，reflect 与绑定循环会自动跟随。

---

## 8. 每步交付模板

接手 agent 输出时统一按此结构：

```
## Step N: 标题
### 改动说明（3-5 句）
### 文件：路径1
<完整代码>
### 文件：路径2
<完整代码>
### 为什么这样写（逐段）
### 验收方法
### 自查清单
```