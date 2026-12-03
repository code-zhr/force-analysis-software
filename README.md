# RodStudio 图片识别版 · 本地整合工程 V0.1.3

> 结构力学**内力图软件**的图片识别整合版：选一张近似水平的连续梁图，自动识别尺寸、支座与荷载，人工核对后一键导入编辑器，直接查看反力、轴力、剪力与弯矩图（数值或符号）。
>
> 全程**本地运行**，不调用任何云端 API。多引擎文字识别融合（Tesseract + PaddleOCR + 本地 Qwen3-VL）。

---

## 这是什么

本工程把三个独立项目整合进 **RodStudio** 的一个入口，形成完整链路：

```
选择图片 ──► 本地文字/几何识别 ──► 对照原图人工核对 ──► 导入编辑器 ──► 求解并查看内力图
```

三个组件各自保留源码、独立编译，通过根 `CMakeLists.txt` 统一输出到同一个 `bin` 目录：

| 目录 | 源码基线 | 语言 / 技术栈 | 职责 |
|---|---|---|---|
| `ImageRecognition` | V0.8.4 | C++17 · Qt6 · OpenCV · Tesseract | 梁/节点/支座/荷载的视觉几何检测 + 模型草案 + Tesseract 快速 OCR |
| `VLM_Test` | V0.3.1 | Python 3.12 · PaddleOCR · Ollama/Qwen3-VL 2B | 基于大模型的文字识别，`recognize_one.py` 提供单图入口 |
| `RodStudioCpp` | v0.18.0 | C++17 · Qt6 | 编辑器、符号/数值模型、反力与内力（轴力/剪力/弯矩）求解 + 图片导入核对窗口 |

> 另有独立的标准版 `RodStudio_Core_v0.1.2`（不含图片识别模块），不在本仓库范围内。

## 当前版本 V0.1.3 的新增

V0.1.3 在 V0.1.2 的基础上加入**三路文字候选的空间匹配与保守融合**：

- 新增默认模式 **多引擎融合**：PaddleOCR + 本地 Qwen 的 V0.3 记录，与 C++ Tesseract 结果按边界框空间位置一对一匹配、规范化比较；
- 依据「一致 / 多数一致 / 部分一致 / 冲突 / 单一来源」分类，**冲突与部分匹配不自动写入模型草案**，只保留在证据页供人工核对；
- 保留「大模型单独识别」与「Tesseract 快速识别」两种对照/排障模式。

详见 [`ARCHITECTURE.md`](ARCHITECTURE.md) 与 [`DUAL_ENGINE_FUSION_V1.md`](DUAL_ENGINE_FUSION_V1.md)。

## 快速开始

### 1. 环境要求

- **必选**：Windows、[MSYS2](https://www.msys2.org/) UCRT64、Qt6、OpenCV、CMake、Ninja、GCC。
- **融合 / 大模型模式额外需要**：Python 3.12 虚拟环境（PaddlePaddle + PaddleOCR）、本机 [Ollama](https://ollama.com/) 及 `qwen3-vl:2b-instruct` 模型、本版本编译时启用的 Tesseract + `eng.traineddata`。
- **Tesseract 快速模式**：不需要 Python 或 Ollama。

### 2. 编译、测试并启动

在项目根目录 PowerShell 中：

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\build_and_run.ps1
```

脚本会完成 CMake 配置、并行编译、CTest，然后启动 RodStudio。若 MSYS2 装在其他位置：

```powershell
.\build_and_run.ps1 -MSYS2Root "D:\msys64"
```

常用开关：

| 开关 | 作用 |
|---|---|
| `-NoLaunch` | 只构建与测试，不启动界面 |
| `-SkipTests` | 关闭测试（不能据此声称检查通过） |
| `-SkipLegacyUiTests` | 只关闭依赖 QtTest 的旧交互测试（新图片核对流程测试仍会运行） |
| `-PythonExe <路径>` | 直接指定融合/大模型模式使用的 Python 解释器 |

### 3. 走通一次图片导入

1. 主界面点 **从图片建立模型**，或按 `Ctrl+I`；
2. 选一张图（首轮建议 `ImageRecognition\samples\` 里的水平梁）；
3. 默认选 **多引擎融合（推荐）**；
4. 点 **开始识别**，核对三个表格（杆长、节点与支座、荷载）与证据页；
5. 勾选「显示识别标记」查看候选编号，对照左边原图修改、排除误检或补充漏检荷载；
6. 核对完勾选确认，点 **导入编辑器**；
7. 回到 RodStudio 后用 **内力图** 菜单查看轴力、剪力、弯矩及受力分析。

完整步骤、输入格式、结果保存位置与故障排查见 [`使用文档.md`](使用文档.md)。

## 目录结构

```
RodStudio_ImageRecognition_v0.1.3/
├── CMakeLists.txt           # 根构建入口（统一输出 build-image-edition/bin）
├── build_and_run.ps1        # 一键配置/编译/测试/启动
├── README.md                # 本文件
├── 使用文档.md               # 详细操作手册
├── ARCHITECTURE.md          # 架构与数据流
├── 00_START_HERE.md         # 原始交付说明（历史记录）
├── DUAL_ENGINE_FUSION_V1.md # 多引擎融合规格
├── V0.1.3_RELEASE_NOTES.md  # 版本发布说明
├── INTEGRATION_REPORT.md    # 整合交付与验证记录
├── ImageRecognition/        # 识别组件（C++）
├── VLM_Test/                # 大模型 OCR 组件（Python）
├── RodStudioCpp/            # 编辑器与求解器（C++）
├── tests/                   # 跨组件整合测试（C++ / Python）
└── verification/            # 验证日志与状态记录
```

## 文档索引

- **[使用文档.md](使用文档.md)** —— 环境准备、编译启动、完整操作流程、输入格式、故障排查
- **[ARCHITECTURE.md](ARCHITECTURE.md)** —— 三组件架构、数据流、融合算法、构建系统
- **[DUAL_ENGINE_FUSION_V1.md](DUAL_ENGINE_FUSION_V1.md)** —— 多引擎融合判定规则与验证边界
- **[V0.1.3_RELEASE_NOTES.md](V0.1.3_RELEASE_NOTES.md)** —— 本版本更新与兼容性说明
- `ImageRecognition/README.md`、`VLM_Test/README_V03.md`、`RodStudioCpp/README.md` —— 各组件自述

## 范围与局限（务必了解）

- 自动识别首版**只面向单根近似水平梁**的连续分段、支座、集中力、均布荷载、力偶与统一参数符号尺寸。
- 编辑器原有的斜杆、模板、多杆结构、内铰仍可**手动**建模，但尚未获得整图自动识别能力。
- **任何识别结果都不是已核实的工程参数，必须人工核对**；融合是保守的候选分类，不是置信度统计，多个引擎也可能犯同一种错误。
- 本工程**未训练新模型**，也**没有证明识别准确率提高**。

## 验证状态

- VLM_Test Python 回归 **43/43 通过**；独立融合原型 **9/9 通过**；
- 已在 Windows 上实际编译并运行软件，多引擎融合模式（PaddleOCR + 本地 Qwen3-VL + Tesseract）实机手动跑通（作者本机验证）；
- C++ 自动化测试（CTest）尚未在实机完整运行，需执行 `build_and_run.ps1` 确认。

完整验证边界见 `verification/v013_cpp_validation_status.md`。

## 许可证

尚未指定开源许可证。所有权利保留；如需发布或再分发，请先与作者确认。
