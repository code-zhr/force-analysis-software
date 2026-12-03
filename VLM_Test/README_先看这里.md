> 2026-12-02：本检查修复副本已升级为 V0.3.1。当前入口、验证范围及变更请先阅读 `00_README_V03_1.md` 和 `V03_Source_Check_Report.md`；下文保留原版历史说明。

# 结构力学图片视觉模型测试台 V0.2

V0.2 在 V0.1 的独立测试程序上增加了 **PaddleOCR 文字区域检测**，并提供“检测框裁剪 + Qwen3-VL 逐框识别”的混合实验。它仍然不会修改 ImageRecognition V0.8.4。

## V0.2 新增功能

1. **PaddleOCR 文字检测**：只负责找出文字区域，输出四边形、像素坐标和归一化坐标。
2. **检测框可视化**：在原图上绘制编号框，保存到 `results/visualizations/`。
3. **检测 + Qwen 逐框识别**：将每个候选文字区域裁剪、适度放大，再逐个交给本地 Ollama/Qwen3-VL 识别。
4. **混合结果 JSON**：保存检测框坐标、Qwen 识别文字、检测分数、裁剪图路径和错误状态。
5. **默认模型修正**：默认优先使用 `qwen3-vl:2b-instruct`，避免误选旧的 thinking 模型。

## 一、先确认 V0.1 基础环境

在本目录 PowerShell 中执行：

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\setup.ps1
```

如果之前已经成功运行 V0.1，通常不需要重新执行 `setup.ps1`。

## 二、安装新增的文字检测依赖

V0.2 使用 PaddleOCR 3.x 的 TextDetection 模块，先采用 CPU 推理，避免一开始就遇到 NVIDIA CUDA 版本匹配问题。

在本目录 PowerShell 中执行：

```powershell
.\setup_detector.ps1
```

该脚本会在本项目 `.venv` 中安装 PaddlePaddle CPU 版本和 PaddleOCR，不会修改系统 Python，也不会修改 ImageRecognition 的 Python 环境。

官方 Windows 安装说明列出 Python 3.9–3.13、64 位 x86_64 环境，并提供 PaddlePaddle CPU 安装方式。若安装失败，不要反复卸载，保留报错信息供排查。

## 三、启动程序

```powershell
.\run.ps1
```

程序启动后：

1. 点击“检测服务”，确认 Ollama 已连接。
2. 模型下拉框选择 `qwen3-vl:2b-instruct`。
3. 左侧双击载入一张测试图片。

## 四、先做文字检测（建议第一项测试）

1. 点击 **“PaddleOCR 文字检测”**。
2. 首次运行会初始化模型并下载权重，可能需要等待。
3. 完成后，左侧预览会显示绿色检测框和编号。
4. 右侧显示检测 JSON。
5. 自动保存的检测 JSON 位于 `results/`，标注图位于 `results/visualizations/`。

检测 JSON 中：
- `polygon_px`：四个顶点的原图像素坐标；
- `bbox_xyxy`：`[x1,y1,x2,y2]` 原图像素边界框；
- `bbox_1000`：相对原图宽高分别归一化到 0–1000 的边界框；
- `score`：文字检测模型的检测分数，不等于最终 OCR 正确率。

注意：PaddleOCR 这一步只检测“哪里像文字”，不会告诉你具体是 `q`、`2a` 还是 `qa²`。框也可能包含图形或相邻字符，必须人工核对。

## 五、再做检测 + Qwen 逐框识别

1. 保持同一张图片。
2. 确认模型为 `qwen3-vl:2b-instruct`。
3. 点击 **“检测 + Qwen 逐框识别”**。
4. 程序会依次裁剪检测框、放大并交给 Qwen。
5. 每个区域识别完成后显示进度。
6. 完成后，左侧预览显示编号和识别文字，右侧显示融合 JSON。

每个候选区域会单独调用一次本地 Qwen，因此候选框越多，总耗时越长。本版单次混合识别最多处理 40 个区域；超过上限时请先只运行文字检测，检查框是否过多。

混合 JSON 的每一项包括：
- `region_id`：检测框编号；
- `text`：Qwen 对裁剪区域的识别结果；
- `bbox_xyxy` / `bbox_1000`：由 PaddleOCR 检测器提供的位置；
- `detector_score`：检测分数；
- `crop_file`：送给 Qwen 的裁剪图片；
- `status`：识别成功、无可辨认文字或调用失败。

## 六、重要限制

- V0.2 的 PaddleOCR 只做文字区域检测，不是 PaddleOCR-VL，也不是完整的公式识别系统。
- Qwen 对裁剪小图的识别仍可能出错；如果检测框把字切断、合并多个标签或框住了图形，Qwen 也可能识别错误。
- `bbox_1000` 是检测模型坐标，不再依赖 Qwen 自己猜坐标；但仍需检查检测框是否真的包住文字。
- `type` 暂时统一为 `unclassified`，不根据孤立裁剪图强行判断节点、尺寸或荷载类别。
- 混合 OCR JSON 仍然不是 RodStudioCpp 可直接导入的结构模型 JSON。它只是下一步与 OpenCV 几何结果融合的中间数据。
- 目前检测器使用 CPU。先验证检测框质量，再考虑 NVIDIA GPU 加速，不建议同时引入 CUDA 变量。

## 七、模型和依赖来源

- PaddleOCR 官方 Text Detection 模块文档：<https://www.paddleocr.ai/main/en/version3.x/module_usage/text_detection.html>
- PaddlePaddle Windows pip 安装文档：<https://github.com/PaddlePaddle/docs/blob/develop/docs/install/pip/windows-pip_en.md>
- Ollama Windows 下载：<https://ollama.com/download/windows>

## 八、目录结构

```text
VLM_Test_V0.2/
├── main.py
├── models/
│   ├── ollama_client.py
│   └── paddle_text_detector.py
├── prompts/
├── test_images/
├── config/config.json
├── setup.ps1
├── setup_detector.ps1
├── run.ps1
├── requirements.txt
└── results/
    ├── crops/
    └── visualizations/
```
