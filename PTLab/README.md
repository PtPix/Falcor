# PTLab · 实时路径追踪实验室

双击 [Compare.cmd](Compare.cmd) 直接看同一帧的两种选灯方法。左侧 **A** 在当前帧做 RIS，右侧 **B** 还复用上一帧的选灯结果。两边都关闭了间接反弹、颜色累积和降噪。先看地面和金球上的噪点，再移动相机看轮廓。

只看实时预览可以双击 [Start.cmd](Start.cmd)。在 **Graphs → Trace** 展开参数。**F6** 显示图面板，**F2** 隐藏界面，**F10** 显示帧率。第一次选择新的算法组合时，Slang 会编译所选文件。

## 第一个实验 · 写一个自己的选灯目标函数

默认 [Studio](scenes/Studio.pyscene) 有 16 盏点光源，其中 3 盏很亮。RIS 先提出多个候选，再按权重选择其中一个测试遮挡。现在试试让饱和的蓝光和红光更容易被选中。

1. 启动 [Compare.cmd](Compare.cmd)，点 **Copy A to B**，让两边都从 RIS 开始。勾选 **Absolute difference**，相同算法的差值应为黑色。
2. 在 [algorithms/target/](algorithms/target/) 中新建 `MyTarget.slang`，写入以下内容。

```slang
// @param peakMix 0.5 0 1
float targetDensity(float3 rgb)
{
    float luma = dot(rgb, float3(0.2126f, 0.7152f, 0.0722f));
    float peak = max(rgb.r, max(rgb.g, rgb.b));
    return lerp(luma, peak, peakMix);
}
```

3. 保存后按 **F5** 或点 **Rescan (F5)**。在 **B - Right → Target** 选择 **MyTarget**，下方会多出 `peakMix` 滑块。A 继续使用 [Luminance](algorithms/target/Luminance.slang)。
4. 把 `peakMix` 从 0 调到 1。0 对应亮度，1 对应 [MaxChannel](algorithms/target/MaxChannel.slang)。差值图显示变化发生在哪里。取消 **Absolute difference**，拖动 **A | B** 分界线，同一位置的噪声更容易比较。也可以切换到 **Light ID** 看选中了哪些灯。
5. 在 **Experiments → New name** 填 `PeakTest`，点 **Save preset**。以后从 **Saved → Load preset** 恢复，或运行 `.\PTLab\Start.cmd -Experiment PeakTest`。

**每个新实现只需一个文件。** 把同类的 `.slang` 复制到同一目录，保留函数签名。启动和 F5 都会重新扫描目录，不需要注册菜单、改 CMake 或编译 C++。文件名用英文字母、数字、下划线，首字符不能是数字。公共辅助函数放在 `.slangh` 中。

## 六个替换位置

| 研究的问题 | 目录和入口 | 现成实现 |
|---|---|---|
| 一条路径如何反弹和终止 | [integrator](algorithms/integrator/) · `integrate` | PathTracing、DirectOnly |
| 如何提出灯光候选 | [sampling](algorithms/sampling/) · `proposeLight` | Uniform、Stratified |
| 拿什么标量给候选打分 | [target](algorithms/target/) · `targetDensity` | Luminance、MaxChannel |
| 如何选中和复用一个样本 | [resampling](algorithms/resampling/) · `directLighting` | Uniform、RIS、Temporal、Spatial |
| 如何在当前帧内滤波 | [denoising](algorithms/denoising/) · `filterCurrent` | Off、Bilateral |
| 如何利用上一帧颜色 | [temporal](algorithms/temporal/) · `resolveColor` | Off、Progressive、EMA、Adaptive |

[Trace.slangh](interfaces/Trace.slangh) 说明前四个函数的输入输出，[Resolve.slangh](interfaces/Resolve.slangh) 说明最后两个。执行顺序如下。

```text
VBufferRT → integrate → filterCurrent → resolveColor → A/B 合成 → ToneMapper
                │
       每次命中计算自发光和 directLighting，再由 scatter 采样下一段方向
                                  │
                 proposeLight → targetDensity → 储水池选样 → 阴影射线
```

- **改 ReSTIR DI** 可以先复制 [Temporal.slang](algorithms/resampling/Temporal.slang)，在 `drawCandidates` 和 `shadeWinner` 之间加入自己的 `reuse` 规则。[Spatial.slang](algorithms/resampling/Spatial.slang) 在重投影位置之外还读上一帧的两个邻居，`spatialRadius` 控制范围。只读上一帧可避免同一轮派发的读写竞争。
- **改颜色历史** 可以先复制 [EMA.slang](algorithms/temporal/EMA.slang)。`reprojectColor` 在重投影无效时返回 false，`blendHistory` 用 alpha 保存有效帧数。[Adaptive](algorithms/temporal/Adaptive.slang) 还参考运动和 3×3 邻域的亮度范围。颜色历史和上面的灯光样本历史彼此独立。
- **改积分器** 可以从 [Path.slangh](algorithms/Path.slangh) 复制路径循环到自己的 `integrate` 中。若直接修改公共辅助函数，两边都会受到影响。BSDF 的 `bs.weight` 已包含余弦和 PDF 校正。`Light draws` 只控制选灯，`BSDF importance` 控制散射方向的采样。
- **增加参数** 时在行首写 `// @param 名字 默认值 最小值 最大值`，在函数中直接使用对应的 float。参数名使用合法的 Slang 标识符，避免和现有变量或同时选中的其他参数重名。需要相机一动就丢弃本侧历史时，另写一行 `// @resetOnCameraMove`，见 [Progressive](algorithms/temporal/Progressive.slang)。
- **新增纹理、阶段或额外的 GPU 派发** 需要扩展 [falcor/](falcor/) 的适配代码。已有接口能访问的资源见 [Trace.rt.slang](falcor/Trace.rt.slang) 和 [Resolve.cs.slang](falcor/Resolve.cs.slang)。修改 C++ 后关闭 Mogwai，用 `-Build` 重建。

## 做可重复的比较

A 和 B 都渲染完整画面，共用场景、相机、首个交点、帧序号和 **Shared seed**，各自保存灯光样本、几何和颜色历史。不同算法可能消耗不同数量的随机数。改变算法、滑块参数或种子会让两边同时重新开始。拖动分界线、调差值增益、切换视图会保留累积。**Reset** 手动重置两边，**Swap** 交换配置。关闭 **Compare A / B** 可以省去第二次追踪和对应显存。

| 想观察什么 | 操作 |
|---|---|
| 单个候选是否退化成普通选灯 | 两边用相同的 Light draws，分别选 Uniform 和 RIS 重采样，Candidates 设为 1。再逐渐增至 16。 |
| 间接反弹的作用 | 用 PathTracing，把 Bounces 从 0 调到 1 再到 2，看金球里何时出现红环。 |
| 当前帧和重建结果 | 运行 `-Experiment Reconstruction`。A 关闭重建，B 使用 Bilateral 和 Adaptive。要分开看两者，再关闭 B 的其中一项。 |
| 单侧处理前后 | 单路运行时选 Raw \| Beauty，左边显示当前帧估计，右边显示同一条路径经过滤波和累积的结果。 |
| 拖影与几何不匹配 | History valid 中白色表示通过重投影检查。移动相机，观察新露出的区域。Normal 显示首个交点的法线。 |
| 差异的位置和强度 | Absolute difference 在色调映射前计算 `abs(A - B) × Gain`。差值能指出两边哪里不同，判断谁更准确还需要参考图。 |

[experiments/](experiments/) 中的 JSON 保存两套配置、各自的 `parameters`、共享种子和显示设置。预设引用算法文件名，不包含源码、相机位置、场景或运行中的历史。保存时请用 1 到 80 个英文字母、数字、下划线或短横线，已有文件不会被覆盖。可以直接参考 [Lighting.json](experiments/Lighting.json) 和 [Reconstruction.json](experiments/Reconstruction.json)。

## 为什么这样加权

设一盏灯未做遮挡的 RGB 贡献为 `f`，目标函数值为 `t`，抽到它的概率为 `q`。每个候选的权重为 `w = t / q`。累计权重为 `S` 时，用 `w / S` 的概率保留新候选。所有候选处理完后，给选中的灯乘上 `W = S / (M × t)`，再测可见性。权重为零的尝试也要计入 M。

例如两盏灯的亮度为 9 和 1，各以一半概率提出。若恰好各提出一次，权重就是 18 和 2。选中亮灯的概率为 90%，乘数为 20 / (2 × 9)。两灯都无遮挡时，无论最后选哪一盏，标量估计都等于 10。若只提出一次，乘数就是 2，这正是均匀选灯的校正。

复用时，把历史样本视作一组候选，用 `t_current × W_previous × M_previous` 作为合并权重。这里的 **M 是候选数，颜色历史的帧数是另一个量**。这个版本限制历史票数，并省略跨表面支持域和可见性的完整偏差校正。它可能有偏，尤其要留意遮挡边缘与高光。

## 运行与验证

在仓库根目录运行。新机器的配置步骤见 [Workspace.md](Workspace.md)。

```powershell
.\PTLab\Start.cmd                                     # Live，1280 × 720
.\PTLab\Compare.cmd                                   # 同帧 A/B，RIS 对 Spatial
.\PTLab\Start.cmd -Experiment Reconstruction           # 同帧 A/B，当前帧对重建结果
.\PTLab\Start.cmd -Preset RIS -Width 960 -Height 540
.\PTLab\Start.cmd -Preset Reference -Scene test_scenes/cornell_box.pyscene
.\PTLab\Start.cmd -Compare -Preset Uniform            # 按 N 遍历八张渲染图
.\PTLab\Start.cmd -Build -Test -Compare               # 增量构建和 GPU 回归测试
```

`-Experiment` 也接受 JSON 路径。场景可以用文件路径或相对于 `media` 的路径。改 [Lab.py](Lab.py) 后重新载入脚本。测试输出在 `build/ptlab/<预设名>/`。默认 Live 测试还会临时创建并移除一个时域算法，检查菜单数据、参数绑定、两侧独立性和预设重载。

**Compare.cmd** 在一张图内比较自己的算法。**Start.cmd -Compare** 额外提供八张可按 **N** 切换的图。Reference 使用均匀选灯和固定相机下的逐帧平均。ReSTIRPT 和 AreaReSTIR 是 Falcor 自带的独立 PathTracer 图，只能整图切换。它们的采样预算和累积方式与学习版不同。

**范围**　学习版支持普通三角形网格和 alpha 测试。ReSTIR DI 只处理首个交点上的解析光源，后续交点使用独立候选。环境和发光网格靠路径命中，纯面光源场景会很慢才收敛。预览滤波会压制极亮样本。运动几何与光照修改会保守清空历史，镜面运动可能拖影。没有接入 DLSS-RR、SHaRC 或完整的 ReSTIR GI。
