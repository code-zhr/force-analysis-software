# RodStudio LocalSuite V0.1.2 — 环境封装与界面简化

基于 V0.1.1 Fixed 完整源码，不修改识别算法、模型权重、求解器或历史样本。

## 功能

- 主图片导入窗口删除 Python 与 recognition_cli 路径输入框；仅提供“大模型识别（PaddleOCR + Qwen）”和“Tesseract 快速识别”两种模式。记住上次模式。
- 独立“环境设置”按钮提供 Python 路径保存、浏览、恢复自动寻找；平时无需打开。使用同一应用标识，沿用 V0.1.1 的 QSettings 中已有路径。
- Python 路径选择优先级：明确指定的 RODSTUDIO_PYTHON 环境变量 → 上次保存的有效路径 → 当前工程 VLM_Test/.venv → 相邻 VLM_Test_V0.2/.venv → 相邻 VLM_Test_V03_1_Checked/.venv → Windows 已知旧环境 D:/VLM_Test_V0.2/.venv/Scripts/python.exe。只选择存在的可执行文件，不遍历全盘或安装依赖；显式启动覆盖无效则报错，不静默忽略。若选中的环境缺少依赖，通过设置更换，暂不自动尝试其它候选。
- 大模型模式异步执行现有 recognize_one.py --check，检查依赖导入及本机 Ollama 模型可用性；通过后才启动实际识别并记住自动选择的路径。预检查不代表真实模型推理已经成功。检查期间可停止；检查失败不静默切换 Tesseract，不允许导入旧结果。
- Tesseract 模式不解析或启动 Python，不依赖 Ollama。两种模式都自动使用当前可执行文件同目录下的 recognition_cli，忽略旧版 CLI 路径设置。
- 路径仍可在独立设置和运行日志中诊断；没有把 Python、Ollama 或权重直接打入源码包。

## 修改文件

- RodStudioCpp/src/imageimportdialog.h/.cpp：界面、路径解析、独立设置、异步环境预检。
- RodStudioCpp/src/main.cpp、根 CMakeLists.txt：版本号 0.1.2。
- tests/image_gui_tests.cpp：保留原真实图片测试及失败防旧结果测试，适配新界面，新增路径控件消失、旧 CLI 路径忽略、快速模式不依赖 Python、设置保存及模式记忆等断言。
- 00_START_HERE.md：新操作说明；旧报告作为历史记录保留。

## 验证与限制

- 本次 Python unittest 43 项全部通过（含模拟后端；不是 Paddle/Qwen 实际推理）。见 verification/v012_python_tests.log。
- 当前容器执行 CMake 配置失败，缺少 Qt6Config.cmake；未编译 V0.1.2 C++，未运行 CTest 或新 Qt 界面测试。见 verification/v012_configure.log。
- 在用户 Windows 上运行 build_and_run.ps1 执行完整编译与测试，不默认跳过测试。需验证两个模式及设置窗口。
- 本次仅封装环境配置，不提升识别准确率，也未制作独立安装包。旧识别环境、Ollama 和模型需要保留。
