# 版本拆分说明：图片识别版 V0.1.3

本目录为完整图片识别版。它包含 RodStudio 核心建模和求解器、ImageRecognition V0.8.4、VLM_Test V0.3.1、图片导入核对窗口及多引擎 OCR 融合。

CMake 开关：`RODSTUDIO_ENABLE_IMAGE_IMPORT=ON`。

默认融合 PaddleOCR、Qwen 与 Tesseract 的文字候选；仍保留大模型单独模式和 Tesseract 单独模式。融合结果保留冲突证据，不将冲突自动写入模型候选。

图片识别自动建模当前仍有范围限制：自动导入主要面向单根近似水平梁；多杆、斜杆和内铰的整图自动识别仍需后续开发。
