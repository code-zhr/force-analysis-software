# RodStudio 图片识别版 V0.1.3

本版本包含 RodStudio 标准版的全部手动建模和内力分析功能，并增加“从图片建立模型”工作流及多引擎文字识别融合。

## 图片识别模式

- **多引擎融合（默认）**：Tesseract + PaddleOCR + 本地 Qwen3-VL；按文字框空间位置对齐，比较一致、部分一致、冲突和单一来源候选。
- **大模型单独识别**：PaddleOCR + 本地 Qwen3-VL。
- **Tesseract 快速识别**：不需要 Python 或 Ollama。

融合规则保守处理：完全一致/多数一致可进入待核对模型候选；公式部分一致和冲突只显示在证据页，不自动择一；Tesseract 检测框之外的候选会作为额外文字提示。任何结果都不是已核实的工程参数，必须人工核对。

## 额外环境

除标准版的 Windows、MSYS2 UCRT64、Qt6、CMake、Ninja、GCC 外，融合和大模型模式还需要：

- Python 3.12 及对应虚拟环境
- PaddlePaddle、PaddleOCR 等项目依赖
- 本机 Ollama 服务及 `qwen3-vl:2b-instruct` 模型
- 本版本编译时启用的 Tesseract 和 `eng.traineddata`

Tesseract 单独模式不需要 Python 或 Ollama。

## 编译和启动

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\build_and_run.ps1
```

详细环境配置、融合规则和图片导入步骤见 `00_START_HERE.md` 与 `DUAL_ENGINE_FUSION_V1.md`。

## 版本隔离

图片识别版继续使用既有应用数据标识 `RodStudioLocalSuite`，尽量保留此前版本的暂存和偏好设置。标准版使用独立的数据目录。

本包是源码工程，不包含 Python 虚拟环境、模型权重或预编译 Windows EXE。
