# RodStudio 本地整合工程

- 先读 00_START_HERE.md 和 INTEGRATION_REPORT.md。用户当前优先打通图片识别、核对、编辑、计算，准确率随后改善。
- 当前集成版基于 ImageRecognition V0.8.4、VLM_Test V0.3.1、RodStudioCpp v0.18.0 源码。根 CMake 统一输出 build/bin，分别编译，避免两个项目的 Model/MainWindow 类型冲突。
- 自动导入只处理近似水平的单根连续梁。不要把编辑器的多杆/斜杆能力说成自动识别能力。
- 保持本地推理，复用用户已有 Python 环境与 qwen3-vl:2b-instruct，不引入外部 AI API。
- 识别候选不得直接进入求解器；必须人工核对并确认。未知尺寸、荷载、方向必须保留未知，不以像素代替工程尺寸，不自动添加内铰。
- 原图、历史基线、已有提示词保持只读。测试夹具、人工答案与文件名不得参与生产识别。
- ImageRecognition/AGENTS.md 仍适用于该组件；本次授权的集成范围以根说明为准，历史“尚未集成”文档作为版本记录保留。
- 执行真实编译、CTest 和相关 Python 检查；分清真实 Tesseract、模拟的 V0.3 接口检查、尚未执行的 Windows/Paddle/Qwen 推理。
- 修改后保留来源 SHA-256 和人工核对记录；不要覆盖用户原项目或自动复用原软件的暂存文件。
