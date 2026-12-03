# V0.3 源码完整性与运行检查报告

检查日期：2026-12-02（北京时间）。输入：`VLM_Test_V03_Source(1).zip`。
交付：在上传源码上制作的独立 V0.3.1 修复副本。

## 检查结论

独立 OCR 测试台所需的项目入口、模型适配器、配置、提示词、评估脚本和 8 张测试图齐全。
原包共 43 个条目，其中 14 个 Python 文件；全部 Python 文件可通过语法解析，原有 15 项单元测试通过。
这些原有测试没有覆盖批量文件覆盖、负号清理、后端失败状态和评估重复计数等问题。
本次补充回归用例并修复，最终 38 项单元测试全部通过。

这份包提供文字/公式的 OCR 中间结果。结构构件、支座与荷载自动建模及内力计算尚未在此测试台集成。
V0.3 的处理逻辑位于 `run_v03.py` 和 `models/ocr_pipeline.py`；原来的 `main.py` 窗口仍运行 V0.2 流程。

## 已确认并处理的问题

| 问题 | 原来的表现及证据 | 修复后的行为 |
| --- | --- | --- |
| 批量裁剪覆盖 | 八图复用同一个 run_id，均写入相同 `region_001.png` 等文件。复现两张图输出同一路径；历史 76 个区域只引用 12 个不同裁剪路径 | 每张图使用独立的 `crops/<run_id>/<image_stem>/` 子目录，批次时间戳包含微秒 |
| 物理量负号丢失 | `clean_response('-F')` 实测返回 `F` | 保留文字前后的减号/负号，不凭邻接位置删除物理符号 |
| 不确定结果被接受 | 未启用 Qwen 时，空文字和 0.1 置信度文字都返回 `recognized` | 空结果、纯图形、低置信度及未核验数学式分别进入相应状态 |
| 后端失败混成看不清 | Paddle/Qwen 调用失败可能最终记为 `unreadable_or_nontext` | 可用后端均失败时记为 `recognition_error`，保留各后端错误 |
| 数学核验配置无效 | `math_markers` 已写进配置却未被读取；高分 `qa²` 不触发核验 | 数学标记实际参与是否调用 Qwen 的决策；关闭 Qwen 时保留待审核 |
| 一框多次命中 | 一个框候选 A/B，对 A、B 两个基准产生两次命中，复现得到 100% | 同一检测区域最多匹配一个基准，采用一对一匹配 |
| 评估掩盖物理差异 | 原规则会统一 A/a、小数点、上下标，并允许 `qa²` 的子串满足 `qa` | 新评分保留大小写、正负号、小数点和上下标，整段匹配；历史归一化函数仍保留供旧代码调用 |
| 失败退出码为成功 | 当前环境运行原脚本，八图全部提示 FAILED，退出码仍是 0 | 运行前检查失败退出 2；逐图或区域后端运行失败退出 1，并保存可追踪报告 |
| 新解压项目无 V0.2 对照 | 原包只携带基线 ZIP，旧脚本只查已解压 `results/` | 优先查 `results/`，否则直接只读访问附带 ZIP，支持 Windows 反斜杠路径 |
| V0.3 标注图没有识别文字 | 绘图函数读 `text`，V0.3 传的是 `cleaned_text` | 同时支持两个版本的文字字段 |
| 配置错误静默失效 | 损坏 JSON、错误路径和 UTF-8 BOM 等情况可能悄悄退回默认配置 | 显式报告配置错误，支持带 BOM 的 UTF-8 配置，并检查常用配置类型/范围 |
| 部分返回格式兼容问题 | NumPy 检测坐标触发多元素布尔值异常；无法解析的识别对象被当成空文字 | 先转换坐标/分数格式；无法解析的识别对象报告识别错误 |
| 拆框右边界少一列 | 分段使用含尾像素索引作为排他右边界 | 使用正确的排他边界，避免拆分字符少取最右像素 |
| 启动和依赖说明不足 | 只有启动旧界面的 PowerShell 入口；新模块直接用 NumPy 却没有单独声明 | 增加 `run_v03.ps1` 与 `--check`；补充 NumPy 依赖；安装脚本同时验证检测/识别类可导入 |

保留了原有检测模型名称、检测阈值、默认关闭预放大、最小边 256px 的裁剪策略，以及 CPU 推理时关闭 MKLDNN 的设置。
新脚本不引入云端推理服务。

## 本次验证证据

| 检查项 | 结果及边界 |
| --- | --- |
| Python 语法解析 | 修复后 15 个 Python 文件全部通过 |
| 单元测试 | `python -m unittest discover -v`，38 项通过；另有原 Ollama 客户端的本地 HTTP 模拟断言通过 |
| 模块导入 | `main` 和 `run_v03` 导入通过；未创建 GUI 窗口、未加载模型 |
| 命令行帮助 | `python run_v03.py --help` 退出 0 |
| 缺依赖的运行前检查 | `python run_v03.py --check` 明确提示缺 PaddlePaddle/PaddleOCR，退出 2；这是预期行为，不是环境已就绪 |
| 八图批量流程 | 用真实的 8 张内置图片和模拟 OCR 后端运行；8 张均写出 JSON/标注图，8 个模拟裁剪路径互不覆盖，8 份 V0.2 基线可读取 |
| 原脚本失败退出复现 | 原脚本在缺 Paddle 的环境中，8 张全部失败仍退出 0；记录在 `verification/original_runner_failure.json` |
| 数据保留 | 8 张测试图、提示词、原配置、`main.py` 及附带的两个历史 ZIP 均保持原始字节 |
| ZIP 完整性 | 交付包通过 ZIP CRC 校验，并附带逐文件 SHA-256 清单 |

本次验证环境是 Linux，Python 3.12.16、Pillow 13.0.0、NumPy 2.3.5。
未安装 PaddlePaddle/PaddleOCR，无法使用用户电脑上的本地 Ollama，因此未执行真实 OCR。
没有 PowerShell 运行时；PowerShell 脚本经过阅读和编码处理，尚未在 Windows 执行。
所有 PowerShell 文件写为带 BOM 的 UTF-8，便于 Windows PowerShell 5.1 读取中文。

## 历史结果复核（仅重算已有 JSON）

下面读取的是随包 `VLM_Test_V0.3_results.zip` 中各图片最新的历史记录。
未重新运行模型，也没有重新逐字确认文字基准；基准来自上传包的 `evaluation/ground_truth_v03.json`。
使用本次严格匹配规则重新计数：

| 图片 | 基准数 | 自动接受命中 | 待审核候选命中 | 未命中 |
| --- | ---: | ---: | ---: | ---: |
| sample_01_simply_supported | 5 | 4 | 1 | 0 |
| sample_02_overhanging_beam | 11 | 9 | 2 | 0 |
| sample_03_point_and_uniform | 10 | 7 | 1 | 2 |
| sample_04_cantilever | 7 | 5 | 1 | 1 |
| hinge_01_book065_pdf078 | 11 | 9 | 1 | 1 |
| hinge_02_book101_pdf114 | 9 | 5 | 1 | 3 |
| simple_hinge_03_book181_fig7_44f | 9 | 7 | 1 | 1 |
| simple_hinge_05_nptel_example5_2 | 7 | 3 | 1 | 3 |
| 合计 | 69 | 49 | 9 | 11 |

“待审核候选命中”只说明至少一个候选和基准文字一致，不代表程序已自动判断正确。
本指标没有空间位置匹配、误检精确率或独立测试集验证，不能作为自动建模准确率。
旧版会统一大小写和数学表示，新旧评分口径不同，不宜直接比较百分数。
原批量裁剪被覆盖后，旧记录的 `crop_file` 可能指向另一张图的内容，无法据此可靠逐框核对；需要用修复版重跑生成独立裁剪。
详细重算数据在 `verification/historical_metric_audit.json`，模拟流程记录在 `verification/eight_image_smoke.json`。

## 用户电脑仍需验证

1. 原 `.venv` 中 PaddlePaddle/PaddleOCR 的真实版本、DLL 加载和 CPU 推理。
2. 检测/识别权重能否从本机缓存加载；无缓存时的首次下载。
3. 本机 Ollama 启动状态、配置模型是否已安装，以及真实逐框核验。
4. Windows PowerShell 脚本执行、旧版 GUI 显示和交互。
5. 修复版实际识别结果、耗时及待审核数量。本次不声称识别准确率提高。

交接文档报告过 Python 3.12.10、PaddlePaddle 3.3.0、PaddleOCR 3.7.0、PaddleX 3.7.2；本次未独立验证这套 Windows 组合。
原依赖使用版本范围而非完整锁定，其他版本组合也没有逐一验证。建议先复用已能运行的原 `.venv`。

## 操作步骤

详细命令见 `00_README_V03_1.md`。在已有项目目录保留原 `.venv`，更新源码后执行：

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\run_v03.ps1 -Check
.\run_v03.ps1
```

第一条运行检查通过后再执行批量识别。
也可以在新解压目录，用原 `.venv` 的 Python 直接执行 `run_v03.py --check` 和 `run_v03.py`，避免覆盖旧项目。
结果保存在 `results_v03/`；本包保留原版 `run.ps1` 供 V0.2 GUI 使用。

## 核对的官方接口资料

- [PaddleOCR Text Detection](https://www.paddleocr.ai/v3.3.0/en/version3.x/module_usage/text_detection.html)
- [PaddleOCR Text Recognition](https://www.paddleocr.ai/v3.3.1/en/version3.x/module_usage/text_recognition.html)

接口资料用于核对结果字段和使用方式；本次运行证据以本报告明确列出的静态检查与模拟流程为准。
