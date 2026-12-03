> 2026-12-02：本检查修复副本已升级为 V0.3.1。当前入口、验证范围及变更请先阅读 `00_README_V03_1.md` 和 `V03_Source_Check_Report.md`；下文保留原版历史说明。

# VLM-Test V0.3 对接文档（供 ChatGPT 接手）

> 本文档用于让接手者无需重读全部代码即可了解 V0.3 的现状、改动、输出格式与遗留问题。

## 1. 项目定位

- **项目**：结构力学图片视觉模型测试台（VLM-Test），源码目录 `D:\VLM_Test_V0.2`。
- **上游关系**：与「ImageRecognition V0.8.4」（结构力学图片识别主项目）相互独立，本测试台不修改主项目。
- **技术路线**：C++/Python 混合生态下，本测试台为纯 Python；CPU 本地推理；**严禁接入云端 API**（Ollama + PaddleOCR 均为本地）。
- **当前阶段目标**：只优化 OCR（文字检测 + 文字识别），**不**做结构元素识别、**不**训练 YOLO、**不**做自动建模。

## 2. 运行环境（已实测可用）

| 项 | 值 |
|---|---|
| Python | 3.12.10（项目内 `.venv` 虚拟环境，`.venv\Scripts\python.exe`） |
| PaddlePaddle | 3.3.0（CPU 版） |
| PaddleOCR | 3.7.0（`paddlex` 3.7.2） |
| 检测模型 | `PP-OCRv5_server_det`（权重已缓存在 `C:\Users\zhr\.paddlex\official_models`） |
| 识别模型 | `PP-OCRv5_server_rec`（同上，已缓存） |
| Ollama | 0.40.19，本地 `http://127.0.0.1:11434` |
| VLM 模型 | `qwen3-vl:2b-instruct`（注意：不要选 `qwen3-vl:2b` 那个 thinking 版） |

## 3. V0.2 → V0.3 的核心改动

V0.2 = PaddleOCR 只做检测 + Qwen3-VL 逐框识别（单引擎）。
V0.3 = 检测调参 + 检测框后处理 + 自适应裁剪 + **双引擎交叉核验**。

| 环节 | V0.2 | V0.3 |
|---|---|---|
| 检测参数 | 默认 | `thresh=0.3, box_thresh=0.3, unclip_ratio=1.6, limit_side_len=1536`，**禁用预放大** |
| 检测框后处理 | 无 | 重叠框去重（IoU/包含率）+ 宽框按垂直投影间隙拆分 |
| 裁剪 | 固定比例放大 | 小框放大到**最小边 256px**（`max_scale=12`，宽框封顶 1400px）+ 白边 |
| 常规识别 | 仅 Qwen3-VL | **`PP-OCRv5_server_rec` 为主引擎**（本地、离线、确定性） |
| 数学/低置信度 | 仅 Qwen3-VL | Qwen3-VL 辅助交叉核验 |
| 输出 | text + status | 双引擎原始输出 + 清洗文字 + 置信度 + `review_needed`/`non_text` 状态 |

### 三个实测得出的关键结论（重要，接手者不要改回去）

1. **PaddleOCR 检测的「预放大」（pre-scale）会丢失小字符**：实测 sample_01 的 `a`、sample_02 的多个 `a` 在 2x/4x 放大后被漏检。因此 `pre_scale.enabled = false`。
2. **裁剪放大到最小边 256px 能大幅提升 PaddleOCR 单字符识别**：`a` 的置信度从 0.24 → 0.95。因此 `crop.target_min_side = 256`。
3. **`box_thresh=0.3` 能恢复漏检的单字符**（sample_02 的 `C` 从漏检恢复）。但再往下调（0.2/0.1）**无法**再找回其他单字符（sample_03 的 `D`、sample_04/hinge_03 的 `C` 等），只会增加噪声——这些是 `PP-OCRv5_server_det` 的检测下限。

## 4. 代码结构

### V0.3 新增/修改的文件

```
VLM_Test_V0.2/
├── models/
│   ├── paddle_text_recognizer.py   # PP-OCRv5_server_rec 识别适配器（新）
│   ├── detection_postprocess.py    # 检测框去重/拆分（纯函数，可单测，新）
│   ├── ocr_pipeline.py             # V0.3 主流水线（新）
│   ├── ollama_client.py            # 未修改（V0.2 复用）
│   └── paddle_text_detector.py     # 未修改（V0.2 复用）
├── evaluation/
│   ├── evaluate.py                 # 归一化 + 对照基准打分（新）
│   └── ground_truth_v03.json       # 八图人工核对文字基准（新）
├── config/
│   └── config_v03.json             # V0.3 配置（新）
├── run_v03.py                      # 无头回归脚本（新，批量跑 8 图 + 出对比报告）
├── main.py                         # 未修改（V0.2 的 Tkinter GUI，仍是旧逻辑）
├── test_detection_postprocess.py   # 单测（新）
├── test_evaluate.py                # 单测（新）
└── results_v03/                    # V0.3 结果输出目录（新，与 V0.2 的 results/ 隔离）
```

### 运行方式

```powershell
cd D:\VLM_Test_V0.2
.\.venv\Scripts\python.exe run_v03.py     # 八图回归，约 90 秒，结果写入 results_v03/
.\.venv\Scripts\python.exe -m unittest test_detection_postprocess test_evaluate test_detector_adapter test_detector_helpers -v
```

## 5. 输出 JSON 格式（对接重点）

每张图生成一个 `results_v03/<run_id>_<图片名>_hybrid_ocr_v03.json`。顶层结构：

```jsonc
{
  "created_at": "...", "app": "VLM-Test", "app_version": "0.3",
  "task": "paddle_detection_postprocess_dual_recognition",
  "image": "绝对路径",
  "image_size": {"width": 249, "height": 146},
  "detector": {"name": "...", "model_name": "PP-OCRv5_server_det", "device": "cpu",
               "engine": "paddle_static", "thresh": 0.3, "box_thresh": 0.3,
               "unclip_ratio": 1.6, "limit_side_len": 1536, "pre_scale": 1.0},
  "detector_elapsed_seconds": 1.14,
  "detector_raw_region_count": 5,     // 后处理前
  "detected_region_count": 5,         // 后处理后
  "postprocess_report": {"deduped": 0, "split_count": 0, "splits": []},
  "recognizer": {"provider": "...", "paddle_model": "PP-OCRv5_server_rec", "ollama_model": "qwen3-vl:2b-instruct"},
  "elapsed_seconds_wall_clock": 15.2,
  "summary": {"recognized": 4, "review_needed": 1, "non_text": 0, "unreadable_or_error": 0},
  "items": [ /* 见下 */ ],
  "visualization_file": "检测框标注图路径",
  "notes": [...],
  "ground_truth": ["qa²","q","a","3a","i)"]   // 仅回归时写入，供比对
}
```

每个 `items[]` 元素（一个文字区域）：

```jsonc
{
  "region_id": 1,
  "bbox_xyxy": [37, 0, 76, 25],          // 原图像素坐标 [x1,y1,x2,y2]
  "bbox_1000": [149, 0, 305, 171],       // 归一化到 0..1000
  "polygon_px": [[37,0],[72,0],[76,20],[41,25]],  // 四点四边形
  "detector_score": 0.82858,             // PaddleOCR 检测置信度（≠识别正确率）
  "split_from": null,                    // 若由宽框拆分而来，记录父框 id
  "crop_file": "原始裁剪图路径",
  "paddle_crop_file": "PaddleOCR 灰度裁剪图路径",
  "paddle_raw": {"text": "$$q^{}$", "score": 0.56843, "elapsed_seconds": 0.63},
  "qwen_raw": {"text": "qa²", "elapsed_seconds": 5.66, "error": null},  // 未调用 Qwen 时为 null
  "cleaned_text": "qa²",                 // 清洗后的最终文字
  "status": "recognized",                // 见下表
  "confidence": "medium",                // high / medium / low
  "review_reason": null,                 // 非 null 时说明为何待审核
  "error": null
}
```

### `status` 取值语义

| 值 | 含义 |
|---|---|
| `recognized` | 已确认（PaddleOCR 高置信，或两引擎一致） |
| `review_needed` | 两引擎结果不一致 / 无法确认，**待人工审核**，`cleaned_text` 为候选值不做最终定论 |
| `non_text` | 检测框只含箭头/梁线/支座等图形，已从识别文字中剔除 |
| `unreadable_or_nontext` | 无任何可辨认文字 |
| `recognition_error` | 引擎调用异常 |

### 双引擎交叉核验的决策规则（在 `ocr_pipeline._reconcile`）

1. PaddleOCR 高置信（`score ≥ 0.85`）且非 LaTeX 垃圾 → 直接采信，不调 Qwen。
2. PaddleOCR 低置信 / 输出 LaTeX 垃圾（`$ \ { } ^ _ frac` 等，数学上标下标会这样）/ 空 → 调 Qwen。
3. Qwen 给出干净文字 → 采信 Qwen；Qwen 也是垃圾/空 → 视情况标 `non_text` 或 `unreadable`。
4. 两者都有干净文字但不一致 → `review_needed`，`cleaned_text` 暂取 Qwen，两套原始输出都保留。

## 6. 评估结果（V0.2 vs V0.3，八图合计，基于人工核对基准 69 个文字）

| 指标 | V0.2 | V0.3 |
|---|---:|---:|
| 命中文字 | 49 | 62（51 高置信 + 11 待审核） |
| 召回率 | 71.0% | **89.9%** |
| 八图稳定性 | — | 全部稳定运行，总耗时约 90 秒 |

漏检集中在**孤立单字符**（`C`、`D`、`q`、`P`、`b`）和极低分辨率图（`simple_hinge_05`，原图仅 1577 字节）。

## 7. 已知限制（接手者需知晓）

1. **单字符漏检**：`PP-OCRv5_server_det` 对极小、低对比度孤立字符召回不足，调阈值无效（已实测）。若要解决需引入经典 CV 二级检测（连通域/轮廓）或换检测模型。
2. **数学上标/下标**：PaddleOCR rec 输出 LaTeX 垃圾，靠 Qwen 兜底，个别仍 `review_needed`。
3. **Qwen 输出有随机性**：温度设为 0，但 Ollama 本地推理仍有细微波动，同一图两次运行个别 `status` 可能微变（总召回率稳定在 90%）。
4. **不是结构模型 JSON**：当前产物是 OCR 中间数据，**不能**被 RodStudioCpp 直接读取。

## 8. 下一步对接目标（待 ChatGPT 接手的方向）

目标：让产物能对接「内力图软件（RodStudioCpp）」所需的结构模型 JSON。

尚缺三步（均不在 V0.3 范围内，需单独评估）：
1. **文字分类**：把 `cleaned_text` 按语义归类（节点标签 A/B/C、荷载 q/P/F、尺寸 2a/2m/4m、单位 kN/m、图注 i)/f)/Figure…）。
2. **几何识别**：识别梁线、支座（固定/铰/滚动）、内铰圆、箭头（OpenCV 或几何检测）。
3. **组装关系**：把「文字 + 几何 + 坐标（bbox_1000 已具备）」拼成 nodes / members / supports / internal_hinges / loads / dimensions 的结构化模型。

**对接前需要用户提供**：RodStudioCpp 期望读入的结构模型 JSON 的完整 schema（字段名、类型、坐标约定），否则无法定义转换层。

## 9. 关键路径速查

- 主流水线：`models/ocr_pipeline.py` → `V03Pipeline.run()`
- 交叉核验逻辑：`models/ocr_pipeline.py` → `_reconcile()` / `_needs_qwen()`
- 检测后处理：`models/detection_postprocess.py`
- 识别适配器：`models/paddle_text_recognizer.py`
- 配置：`config/config_v03.json`
- 评估与基准：`evaluation/evaluate.py`、`evaluation/ground_truth_v03.json`
