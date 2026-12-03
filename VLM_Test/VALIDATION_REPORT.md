> 2026-12-02：本检查修复副本已升级为 V0.3.1。当前入口、验证范围及变更请先阅读 `00_README_V03_1.md` 和 `V03_Source_Check_Report.md`；下文保留原版历史说明。

# VLM-Test V0.2 验证记录

更新日期：2026-12-01

## 本地静态验证

- [x] main.py Python 语法编译检查
- [x] models/ollama_client.py Python 语法编译检查
- [x] models/paddle_text_detector.py Python 语法编译检查
- [x] 检测框解析与 0–1000 坐标归一化单元测试（模拟 PaddleOCR 输出）
- [x] 检测框可视化函数的静态检查
- [x] 检测区域裁剪、放大函数的静态检查
- [x] Ollama 客户端支持逐裁剪图设置较小 num_predict
- [x] 保留原有 8 张内置测试图片和 V0.1 功能
- [x] 默认模型设置为 qwen3-vl:2b-instruct

## 尚未在用户电脑验证

- [ ] PaddlePaddle 3.3.0 CPU 在用户当前 Python 环境安装成功
- [ ] PaddleOCR 首次下载 PP-OCRv5_server_det 权重成功
- [ ] PaddleOCR 在 8 张结构力学图片上的检测框质量
- [ ] 检测框是否能完整覆盖小字号、上下标和尺寸文字
- [ ] Qwen3-VL 对检测框裁剪图逐框识别的真实准确率
- [ ] 混合识别的实际耗时
- [ ] NVIDIA GPU 加速（本版本默认 CPU，不宣称已使用 GPU）

## 重要说明

本地模拟测试不能替代用户电脑上的真实 PaddleOCR / Qwen3-VL 推理。本版本的目标是建立可执行实验流程，最终检测框和识别结果仍需人工核对。
