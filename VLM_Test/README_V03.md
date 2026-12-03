> 2026-12-02：本检查修复副本已升级为 V0.3.1。当前入口、验证范围及变更请先阅读 `00_README_V03_1.md` 和 `V03_Source_Check_Report.md`；下文保留原版历史说明。

# VLM-Test V0.3 — OCR 识别能力优化

V0.3 在 V0.2 的「PaddleOCR 检测 + Qwen3-VL 逐框识别」基础上，把识别从**单一 VLM 引擎**升级为**双引擎交叉核验**，并加入检测框后处理与自适应裁剪。V0.2 的所有文件保持不变，V0.3 结果单独写入 `results_v03/`。

## 一、相对 V0.2 的改动

| 环节 | V0.2 | V0.3 |
|---|---|---|
| 文字检测 | PP-OCRv5_server_det 默认参数 | 调参 `box_thresh=0.3`（提高单字符召回），禁用会丢失小字符的预放大 |
| 检测框后处理 | 无 | 重叠框去重 + 宽框按垂直投影间隙拆分 |
| 裁剪 | 固定比例放大 | 小框放大到最小边 256px（单字符置信度 0.2 → 0.95） |
| 常规识别 | 仅 Qwen3-VL | **PP-OCRv5_server_rec 主引擎**（本地、离线、确定性） |
| 数学/低置信度 | 仅 Qwen3-VL | Qwen3-VL 辅助交叉核验 |
| 结果输出 | text + 状态 | 原始框、检测分、裁剪图、PaddleOCR 原文、Qwen 原文、清洗文字、置信度、`review_needed`/`non_text` 状态 |

**核心原则**：所有识别都落在真实本地引擎上（PaddleOCR rec + Ollama Qwen），未接入任何云端 API，未破坏 Ollama 本地推理方式。低置信度/两引擎不一致的结果标记 `review_needed`（待人工审核），**不做猜测补全**。

## 二、新增/修改文件

```
新增：
  models/paddle_text_recognizer.py    # PP-OCRv5_server_rec 识别适配器
  models/detection_postprocess.py     # 检测框去重/拆分（纯函数，可单测）
  models/ocr_pipeline.py              # V0.3 主流水线（检测→后处理→裁剪→双引擎识别→交叉核验）
  evaluation/evaluate.py              # 归一化 + 对照基准打分
  evaluation/ground_truth_v03.json    # 八张图人工核对文字基准
  config/config_v03.json              # V0.3 配置
  run_v03.py                          # 无头回归脚本（八图批量 + 对比报告）
  test_detection_postprocess.py       # 后处理单测
  test_evaluate.py                    # 评估器单测
  README_V03.md

未修改（保留 V0.2）：
  main.py、models/ollama_client.py、models/paddle_text_detector.py、config/config.json
  prompts/、requirements*.txt、setup*.ps1、run.ps1
```

## 三、运行方式

```powershell
# 1. 确保 Ollama 已启动，且已有 qwen3-vl:2b-instruct
# 2. 确保已执行过 setup_detector.ps1（PaddleOCR det + rec 权重已下载）
# 3. 运行八图回归（约 1 分钟，结果写入 results_v03/）
.\.venv\Scripts\python.exe run_v03.py
```

产物：
- `results_v03/*_hybrid_ocr_v03.json` — 每张图的完整 OCR 结果（含双引擎原始输出与状态）
- `results_v03/crops/<run_id>/` — 原始裁剪图 + PaddleOCR 灰度裁剪图
- `results_v03/visualizations/*.png` — 检测框 + 识别文字可视化
- `results_v03/summary_v03.json` — 逐图指标 + V0.2 基线对照
- `results_v03/comparison_v02_v03_*.md` — V0.2 vs V0.3 对比报告

## 四、结果字段说明

每个区域（`items[]`）包含：
- `bbox_xyxy` / `bbox_1000` / `polygon_px` — 原始检测框（像素 + 归一化）
- `detector_score` — PaddleOCR 检测置信度
- `crop_file` / `paddle_crop_file` — 原始裁剪图 / PaddleOCR 灰度裁剪图
- `paddle_raw.text` / `paddle_raw.score` — PaddleOCR 识别原文与置信度
- `qwen_raw.text` — Qwen3-VL 识别原文（仅在需要交叉核验时调用）
- `cleaned_text` — 清洗后的识别文字
- `status` — `recognized` / `review_needed`(待人工审核) / `non_text`(纯图形) / `unreadable_or_nontext` / `recognition_error`
- `confidence` — `high` / `medium` / `low`
- `review_reason` — 需要人工审核的原因

## 五、已知限制

1. **单字符漏检**：PP-OCRv5_server_det 对极小、低对比度的孤立字符（部分 A/B/C/D/P 标签）召回不足，调低阈值也无法恢复（实测）；这部分是本阶段的已知检测上限。
2. **数学表达式的上标/下标**：PaddleOCR 会输出 LaTeX 垃圾（如 `$q^{}$`），已通过 Qwen 交叉核验兜底，但个别仍标记 `review_needed`。
3. `results_v03/` 是 OCR 中间数据，不是 RodStudioCpp 可直接导入的结构模型 JSON。
