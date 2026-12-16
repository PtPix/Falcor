# PTLab · 实时路径追踪实验室

**先看一次采样怎么变成一个像素。** 默认场景里有 16 盏点光源，只有 3 盏很亮。均匀抽一盏，超过八成的概率会抽到弱光。能不能先试几个候选，最后只发一条阴影射线？

双击 [Start.cmd](Start.cmd) 直接看成片。要比较算法，双击 [Compare.cmd](Compare.cmd)，也可以在仓库根目录运行下面这条命令。

```powershell
.\PTLab\Start.cmd -Compare -Preset Uniform
```

按 **N** 切换到下一张图，或在 **Graphs → Active Graph** 里选。展开 **Trace** 调参数，**F6** 显示图面板，**F2** 隐藏界面，**F10** 显示帧率。第一次进入 Falcor 自带的两张图会编译更多着色器。

## 第一轮只看选灯

先把 `Indirect bounces` 调到 **0**，在同一张学习图里切换 `Direct light`。关掉 `Color history` 和 `Edge-aware filter`。看地面、红环内侧和金球上的高光。

| 预设 | 每个像素做什么 | 值得验证的事 |
|---|---|---|
| Uniform | 随机选 1 盏灯，乘上灯数 | 偶尔选中强光时为什么会很亮？ |
| RIS | 默认试 8 个候选，按贡献选 1 个 | 把 Candidates 调到 1，应退化成 Uniform。再调到 16，切换分层采样。 |
| Temporal | ReSTIR DI，合并上一帧同一表面的样本 | 颜色累积仍关闭，选灯结果已经受历史影响。 |
| Spatial | 再合并上一帧重投影位置附近的两个样本 | 切到 Light ID 看相邻像素的相关性。 |

每个预设有独立参数。要做单变量实验，留在同一张图里调下拉框。上面四个模式都只对选中的有效样本追踪阴影。候选评估本身也有开销。

## 第二轮再打开反弹和重建

- **Live** 默认每像素每帧追一条路径，允许 2 次间接反弹。把反弹数从 0 调到 1 再到 2，看金球里何时出现红环。关闭 BSDF 重要性采样，观察镜面噪声。
- **Raw | Beauty** 左边是当前帧的路径估计，右边经过空间滤波和颜色历史。两边共享同一条路径和选灯结果。对照时先关滤波，再关颜色历史，就能分清两者的作用。
- **History valid** 白色表示重投影通过几何检查。移动相机，看轮廓处新露出的表面变黑。**Normal** 看首个交点的法线。
- **Reference** 使用同一套路径积分器、均匀选灯和静态逐帧平均。移动相机会从头算。它用于检查相同反弹上限下的亮度趋势，短时间内仍会有噪声。
- **ReSTIRPT / AreaReSTIR** 调用 Falcor 自带的 PathTracer 和 AccumulatePass，对照完整路径的复用方式。它们共用场景与显示设置，采样预算和累积方式不同，截图不能直接当等成本对比。

## 每次只读一个函数

```text
VBufferRT ──首个交点、视线、运动矢量──→ integrate ──→ filterCurrent ──→ resolveColor ──→ ToneMapper
                                         │
                       每一跳  自发光 + directLighting → scatter → 下一次求交
```

| 想改什么 | 从这里开始 | 保持的约定 |
|---|---|---|
| 反弹和终止条件 | [Path.slangh](algorithms/Path.slangh) 的 `integrate` | throughput 只乘已经走过的路径段。最后一个交点仍计算直接光。 |
| 灯光分布、BSDF 方向 | [Sampling.slangh](algorithms/Sampling.slangh) 的 `proposeLight`、`scatter` | 选灯返回样本和选择概率的倒数。BSDF 返回值已含余弦和 PDF 校正。 |
| 加权抽样 | [Reservoir.slangh](algorithms/Reservoir.slangh) 的 `offer`、`finish` | 用一个样本代表 M 次尝试，保留归一化乘数 W。 |
| ReSTIR 变体 | [Direct.slangh](algorithms/Direct.slangh) 的 `directLighting`、`reuse` | 历史样本必须在当前表面重新估价。只读取上一帧，避免读写竞争。 |
| 历史拒绝 | [Reprojection.slangh](algorithms/Reprojection.slangh) | 运动矢量是上一帧 UV 减当前 UV。用法线和相对距离排除不匹配的表面。 |
| 空间降噪 | [Filter.slangh](algorithms/Filter.slangh) 的 `filterCurrent` | 输入当前帧线性 RGB 和几何信息，输出线性 RGB。 |
| 时域重建 | [Temporal.slangh](algorithms/Temporal.slangh) 的 `resolveColor` | 历史 RGB 存线性颜色，A 存有效帧数。改 EMA 的 24 帧上限就能观察稳定性和拖影的取舍。 |
| 换整条渲染链 | [Lab.py](Lab.py) 的 `build_graph` | 新预设共用 Visibility 和 Display。 |

从启动器打开后，修改已有的 Slang 文件，保存并按 **F5**。改 Python 图后重新载入脚本。改 C++ 或添加新文件后，关闭 Mogwai，更新 [CMakeLists.txt](CMakeLists.txt) 并用 `-Build` 启动。DXR 注册、资源绑定和历史纹理都在 [falcor/](falcor/)，只替换上述函数时可以跳过整个目录。

## 为什么这样加权

设一盏灯未做遮挡的 RGB 贡献为 `f`，亮度为 `t`，抽到它的概率为 `q`。每个候选的权重为 `w = t / q`。累计权重为 `S` 时，用 `w / S` 的概率保留新候选。所有候选处理完后，给选中的灯乘上 `W = S / (M × t)`，再测可见性。权重为零的尝试也要计入 M。

例如两盏灯的亮度为 9 和 1，各以一半概率提出。若恰好各提出一次，权重就是 18 和 2。选中亮灯的概率为 90%，乘数为 20 / (2 × 9)。两灯都无遮挡时，无论最后选哪一盏，标量估计都等于 10。若只提出一次，乘数就是 2，这正是均匀选灯的校正。

复用时，把历史样本视作一组候选，用 `t_current × W_previous × M_previous` 作为合并权重。这里的 **M 是候选数，颜色历史的帧数是另一个量**。这个版本限制历史票数，并省略跨表面支持域和可见性的完整偏差校正。它可能有偏，尤其要留意遮挡边缘与高光。

## 运行与验证

```powershell
.\PTLab\Start.cmd                                    # Live，1280 × 720
.\PTLab\Start.cmd -Preset RIS -Width 960 -Height 540
.\PTLab\Start.cmd -Preset Reference -Scene test_scenes/cornell_box.pyscene
.\PTLab\Start.cmd -Build -Test                        # 增量构建，验证学习版
.\PTLab\Start.cmd -Compare -Test                      # 额外执行全部八张图
```

默认 [Studio](scenes/Studio.pyscene) 全部由脚本生成。其他场景可以传文件路径，或传相对于 `media` 的路径。需要已配置的 Falcor 构建目录，初次配置见[环境与仓库说明](Workspace.md)。单图模式显存占用更低。测试输出在 `build/ptlab/<预设名>/`，包含截图和 Mogwai 日志。

**范围**　学习版支持普通三角形网格和 alpha 测试。ReSTIR DI 只处理首个交点上的解析光源，后续交点使用独立候选。环境和发光网格靠路径命中，纯面光源场景会很慢才收敛。预览滤波会压制极亮样本。运动几何与光照修改会保守清空历史，镜面运动可能拖影。没有接入 DLSS-RR、SHaRC 或完整的 ReSTIR GI。
