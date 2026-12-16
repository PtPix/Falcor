# 工程边界与环境

## 这次整理的基线

2026-12-16 拉取 [PtPix/Falcor](https://github.com/PtPix/Falcor) 后，分支关系如下。这里的 “9.0” 指仓库中的发布提交。

| 位置 | 提交 | 内容 |
|---|---|---|
| NVIDIA Falcor 9.0 | `759aad03` | 引擎、Mogwai、VBufferRT、PathTracer 和 ReSTIR PT 等 |
| 原本地 master | `0a36c1c3` | 新增 RasterGBuffer 和 GeometryDebugPass |
| origin/master | `c6e31421` | 在本地提交之后又有 6 个提交。完善了 BasePass，换掉旧几何调试入口，加入 DeferredLighting、RealtimePT、场景和笔记 |
| codex/pt-lab | 从 `c6e31421` 创建 | 保留远端实验，单独接入这个目录 |

本地原分支没有独有提交。两端已有提交相差 28 个文件，新增 5,368 行、删除 499 行，其中两份 HTML 笔记就占新增的 3,817 行。用下面的命令可以重看这次比较，结果不随远端继续更新而改变。

```powershell
git log --oneline 0a36c1c3..c6e31421
git diff --stat 0a36c1c3 c6e31421
git diff --stat 759aad03 c6e31421
git -C external/pybind11 diff
```

旧 [RealtimePT](../Source/RenderPasses/RealtimePT/PTIntegratorNaive.rt.slang) 适合复习 DXR 入口。它的直接光函数返回零，首个命中后就终止。[RasterGBufferBase](../scripts/RasterGBufferBase.py) 和 [DeferredLighting](../scripts/DeferredLighting.py) 仍可独立打开。旧的 GeometryDebugPass 可以在 `0a36c1c3` 找到。原有 [框架规格](../Doc/RealtimePT_Framework_Spec.md) 记录了早期路线，PTLab 当前的入口和约定见 [README](README.md)。

## 怎样避免再次陷入基建细节

- 新实验全部放在 `PTLab/`。根 CMake 只增加一行插件目录注册，根 README 只加导航。远端已有实验和 Falcor SDK 都保留原路径。
- [Lab.py](Lab.py) 组装渲染图。VBufferRT 提供首个交点、视线和运动矢量。[experiments/](experiments/) 保存 A/B 参数组合，用同一张图就能比较自己的两个实现。
- [algorithms/](algorithms/) 放算法。[interfaces/](interfaces/) 说明每个函数的输入输出。复制同类的 `.slang`，改名、写函数、按 F5，即可在下拉框中选择。浮点参数由 `// @param` 声明。
- [falcor/](falcor/) 管接入。[Algorithms.cpp](falcor/Algorithms.cpp) 发现算法并组装着色器，[Experiment.cpp](falcor/Experiment.cpp) 管预设和对比界面，[LabPass.cpp](falcor/LabPass.cpp) 分配资源与派发。A/B 各有一套上一帧的灯光样本、表面信息和颜色历史。只在新增阶段、资源或改变求交方式时才需深入这一层。
- [RTXPT 说明](https://github.com/NVIDIA-RTX/RTXPT#overview) 描述了参考模式、实时模式和多种重建技术。这里借鉴同场景对照的做法，主路径留在几十行的积分循环里。要读更完整的重采样实现，可从 [Falcor ReSTIRPathTracing](../Source/Modules/ReSTIRPathTracing) 进入。

## 本机和新环境

本机可直接运行 [Start.cmd](Start.cmd)。启动器复用已配置的构建目录，缺少插件或可执行文件时构建 Mogwai。可以用 `-BuildDir` 指定其他构建目录，用 `-Config Debug` 选择多配置构建的 Debug 版本。启动器只为子进程设置开发模式与实验参数。与仓库自带的 Packman 启动脚本一样，PowerShell 的执行策略参数仅作用于本次脚本进程。

本机验证用的是 VS 2022、Ninja、CMake 4.4.2、`cmake-build-debug`、D3D12 和 RTX 5070 Ti。缓存里已指定本地 Agility SDK、DXC、NVAPI、DLSS 的路径。工作区原有两处未提交的差异独立保留，迁移机器前要核对。

- [Macros.h](../Source/Falcor/Core/Macros.h) 的 Agility SDK 版本从 717 改为 721。本机 D3D12Core.dll 是 1.721.1，和 721 一致。上游 [external/CMakeLists.txt](../external/CMakeLists.txt) 默认拉取 1.717.0-preview。在干净克隆里用上游默认值时，让宏和 DLL 继续成对匹配。
- `external/pybind11/CMakeLists.txt` 最低 CMake 版本从 3.4 改为 3.5。6 个子模块的提交指针均与仓库记录相同。这个本地修改在子模块内部，主库不会记录它。

新机器先按 [Falcor 构建说明](../README.md) 准备 Windows SDK、VS 2022 和 DXR 显卡，再从仓库根目录运行 `.\setup_vs2022.bat` 和 `.\PTLab\Start.cmd -Build`。首次配置需下载 Falcor 依赖。日常只改 Slang 不需重复配置。

本次访问 GitHub 仓库首页时，单次测得 DNS 约 30 ms，首字节约 2.26 s，总耗时约 12.17 s。Git 获取远端更新成功。这次延迟主要在连接及传输阶段，未改系统 DNS、代理或 Git 全局配置。
