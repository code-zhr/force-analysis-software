# VLM-Test V0.3.1 检查修复版

这份源码是独立的本地 OCR 测试台：PaddleOCR 检测/识别 + Ollama Qwen3-VL 交叉核验。
本次处理范围是源码完整性和运行问题，保留原有检测模型、检测参数、裁剪放大策略及 8 张测试图。
检查结论与修改明细见 `V03_Source_Check_Report.md`。

## 先选对入口

| 入口 | 功能 |
| --- | --- |
| `run.ps1` / `main.py` | 原 V0.2 图形界面 |
| `run_v03.ps1 -Check` | V0.3.1 运行前检查，不下载模型或进行 OCR |
| `run_v03.ps1` / `run_v03.py` | V0.3.1 八图批量 OCR，结果在 `results_v03/` |

## 已有原项目环境

建议先备份原项目源码，再把本文件夹内的源码复制到原项目目录。
保留现有 `.venv` 和 `results/`，不需要删除已有环境或历史结果。
在项目文件夹内打开 VS Code 终端，使用 PowerShell：

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\run_v03.ps1 -Check
```

检查通过后运行：

```powershell
.\run_v03.ps1
```

也可以用原虚拟环境直接运行解压后新目录中的脚本，避免覆盖旧源码。
例如先在新目录打开终端，然后按原项目位置调整 Python 路径：

```powershell
& 'D:\VLM_Test_V0.2\.venv\Scripts\python.exe' '.\run_v03.py' --check
& 'D:\VLM_Test_V0.2\.venv\Scripts\python.exe' '.\run_v03.py'
```

## 全新目录、尚无虚拟环境

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\setup.ps1
.\setup_detector.ps1
.\run_v03.ps1 -Check
.\run_v03.ps1
```

Ollama 需要已启动，并已在本机安装 `config/config_v03.json` 中指定的模型。
PaddleOCR 首次加载模型时，如本机没有权重缓存，仍需要下载权重；准备完成后的推理在本地执行。
本包未包含 `.venv`、Paddle 权重或 Ollama 模型。

如配置 `recognition.use_qwen=false`，运行前检查不要求 Ollama；低置信度和数学表达式仍保留为待审核。

## 结果与错误

- 每图 JSON：`results_v03/<run_id>_<image_stem>_hybrid_ocr_v03.json`。
- 每图裁剪：`results_v03/crops/<run_id>/<image_stem>/`。
- 标注图：`results_v03/visualizations/`。
- 总表：`results_v03/summary_v03.json`；逐图历史 JSON 保留不同时间戳。
- 退出码：0 表示本次批量无运行失败；1 表示图片处理或识别后端有失败；2 表示运行前检查未通过。
- `review_needed` 需要人工核对；`recognition_error` 表示后端调用出错。

## 自检与验证范围

```powershell
.\.venv\Scripts\python.exe -m unittest discover -v
```

本次已通过 38 项单元测试，并使用模拟后端对 8 张图片验证了保存及报告流程。
真实 PaddleOCR / Qwen 推理、Windows PowerShell 脚本执行和 GUI 交互尚待用户电脑验证。
`verification/eight_image_smoke.json` 明确标记为模拟结果，不是 OCR 准确率报告。
原有 `README_V03.md`、`VALIDATION_REPORT.md` 和交接文档记录的是旧版情况；本次以此文件及检查报告为准。
