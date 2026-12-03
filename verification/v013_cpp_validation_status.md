# V0.1.3 C++ 融合集成验证状态

日期：2026-12-02

> **更新（2026-12-10，作者本机 Windows 实机验证）**：软件已实际编译并运行，多引擎融合模式（PaddleOCR + 本地 Qwen3-VL + Tesseract）实机手动跑通；但 CTest 自动化测试尚未在实机运行。下文「未执行 / Windows 目标机验证」中关于 CTest 的部分仍未完成。

## 已执行

- VLM_Test Python 回归：43/43 通过（日志：`v013_vlm_python_tests.log`）。
- 独立双引擎融合 Python 原型：9/9 通过（日志：`v013_fusion_prototype_tests.log`）。
- CMake 根项目版本、融合源文件登记、CLI `--fuse-ocr` 参数、GUI 三模式配置及新增测试目标已做源码静态核对。

## 未执行（当前环境缺少依赖）

尝试配置完整图片识别版：

```bash
cmake -S . -B build-image-edition -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DRODSTUDIO_ENABLE_IMAGE_IMPORT=ON \
  -DBUILD_TESTING=ON
```

配置在 `ImageRecognition/CMakeLists.txt` 的 `find_package(Qt6 6.4 REQUIRED COMPONENTS Core)` 处停止，因为当前执行容器没有 Qt6 开发包（缺少 `Qt6Config.cmake`）。当前容器也没有可用的 OpenCV C++ 开发包。因此：

- V0.1.3 C++ 源码未在本容器编译；
- 新增的 `dual_engine_fusion_tests`（10 个场景）尚未执行；
- CLI 融合合同测试尚未执行；
- GUI 三模式测试尚未执行；
- 没有在本容器运行真实 Tesseract/PaddleOCR/Qwen 融合推理。

## Windows 目标机验证

请在 MSYS2 UCRT64、Qt6、OpenCV、Tesseract 开发依赖齐全的 Windows 环境中运行：

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\build_and_run.ps1
```

如果只有旧版 QtTest 依赖缺失，可运行 `.\build_and_run.ps1 -SkipLegacyUiTests`，但仍应保留其它测试。完成后重点检查：

1. 默认模式为“多引擎融合”；
2. `D:/VLM_Test_V0.2/.venv/Scripts/python.exe` 可通过环境检查；
3. Ollama 中 `qwen3-vl:2b-instruct` 可用；
4. C++ Tesseract 初始化成功；
5. 识别证据页能看到 PaddleOCR、Qwen、Tesseract 三路读数与融合状态；
6. 冲突和部分公式不自动填入模型草案；
7. Tesseract-only 和 V0.3-only 两个对照模式仍可运行。
