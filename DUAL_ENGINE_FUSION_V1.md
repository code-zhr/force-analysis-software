# 多引擎文字识别融合 V1.0（RodStudio 图片识别版 V0.1.3）

## 集成范围

本次将独立实验中的保守融合逻辑接入正式图片识别版。标准版源码和 CMake 选项不变；只更新图片识别版。

## 正式调用流程

1. 桌面端默认选择“多引擎融合”。
2. `recognize_one.py` 执行 PaddleOCR + 本机 Qwen，生成带原图 SHA-256、图像尺寸和区域边界框的 V0.3 记录。
3. C++ `recognition_cli --ocr-json <record> --fuse-ocr` 校验原图哈希和尺寸。
4. `RecognitionWorkflow` 同时运行原有 C++ Tesseract OCR。
5. `fuseDualEngineOcr` 将 Tesseract 候选与 V0.3 区域按边界框空间位置一对一匹配。
6. 输出 `dual_engine_fusion` 证据，并将允许进入草案的候选送入既有模型构建器。
7. 核对页显示各区域 PaddleOCR、Qwen、Tesseract 原始读数、融合状态、建议文字及是否进入草案。

## 判定规则

- **agreement**：至少两个有效来源规范化后完全相同，且无异议来源。
- **majority_agreement**：三个来源中至少两个完全相同，保留异议来源。
- **partial_support_review**：公式/字符串存在前缀或部分一致，例如 `qa` 与 `qa²`；不自动加入模型候选。
- **conflict_review**：不同来源给出不同读数；不自动择一。
- **single_engine_review**：仅一个来源有效。V0.3 原来已标记 `recognized` 的单源候选保持兼容；Tesseract 单源候选也保留；V0.3 单独的 `review_needed` 不升级为已接受候选；已知 `non_text` 图形区域不会误报为 OCR 冲突。
- **Tesseract-only**：Tesseract 在 V0.3 检测框外发现的文字作为额外候选，并在 `unmatched_tesseract` 中单独记录。

规范化仅用于比较，不会覆盖原始读数。LaTeX 片段、空白/图形内容不参与投票，但仍保留在 V0.3 原始证据中。Qwen 不提供可校准置信度，因此不伪造 Qwen 概率；候选置信度沿用参与结果中真实存在的 Paddle/Tesseract 分数。

## 模式

- `fusion`：V0.3 + Tesseract，需 Python/PaddleOCR/Ollama/Qwen/Tesseract。
- `vlm`：保留原有 V0.3 单独模式。
- `tesseract`：保留原有 Tesseract 单独模式，不启动 Python。

## 新增/修改的关键文件

- `ImageRecognition/src/infrastructure/dual_engine_fusion.h/.cpp`：空间匹配、候选规范化、投票/冲突判定、证据和叠加标记。
- `ImageRecognition/src/application/recognition_workflow.*`：融合模式同时运行 Tesseract 与 V0.3。
- `ImageRecognition/src/cli/main.cpp`：新增 `--fuse-ocr`，验证记录哈希、允许部分 V0.3 区域失败后继续融合。
- `ImageRecognition/src/infrastructure/result_json.cpp`：导出引擎来源、各引擎原文、融合状态和理由。
- `RodStudioCpp/src/imageimportdialog.cpp`：默认融合模式、模式记忆、融合证据页、部分 V0.3 失败时使用已保存区域继续。
- `ImageRecognition/tests/dual_engine_fusion_tests.cpp`：融合规则单元测试。
- `ImageRecognition/tests/cli_contract_test.cpp`、`tests/image_gui_tests.cpp`：CLI 融合入口和三模式界面契约测试。

## 已完成的自动检查

- 独立实验原型的 Python 单元测试：9/9 通过。
- 本次新增 C++ 融合单元测试：已编写 10 个场景，覆盖多数一致、冲突、公式部分一致、V0.3 单源兼容、review-needed 不升级、Tesseract 检测框外补漏、尺寸校验、Tesseract 不可用拒绝。
- CLI 合同测试增加 `--fuse-ocr` 无 `--ocr-json` 拒绝，以及真实 CLI 生成融合证据的路径。
- GUI 合同测试更新为三种模式并检查新安装默认融合。
- ZIP CRC 和 SHA-256 清单将在打包时重新生成。

## 未完成/必须在 Windows 验证

当前执行环境没有 Qt6/OpenCV C++ 开发包，因此本次 C++ 改动未能真实编译，新增 C++/GUI/CLI 测试也尚未执行。不能将“测试代码已编写”描述成“测试通过”。需要在用户 MSYS2 UCRT64 环境运行 `build_and_run.ps1`。

本轮融合只针对 OCR 文字区域和文字候选；没有融合梁、节点、支座、箭头等视觉几何识别。Tesseract 与 V0.3 的区域框匹配依赖空间重叠/距离阈值，复杂公式可能因一个引擎分词、另一个引擎整词而未能正确配对。多个引擎也可能犯同一种错误。最终尺寸、荷载、方向、作用位置仍需人工核对。
