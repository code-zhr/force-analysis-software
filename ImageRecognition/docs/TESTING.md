# 自动测试与回归说明

先在包含 CMakeLists.txt 的目录运行。没有引入 GoogleTest 等测试框架；C++ 测试使用 Qt Core、OpenCV、CTest 与始终执行的 CHECK。

## Windows 一条命令

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build_and_run.ps1 -NoLaunch -RequireOcr
```

脚本检查英文模型、配置 Release、编译 GUI/CLI/测试并运行 CTest。去掉 -NoLaunch 则测试通过后启动 GUI。-MSYS2Root 可指定非默认安装位置。-SkipTests 只供明确需要跳过执行时使用，不是完成验证的方式。

-RequireOcr 使编译期缺 OCR 或运行期 OCR 未初始化都失败；不会把四图 OCR 跳过当作完整通过。普通可选 OCR 构建在不可用时明确显示四项 Skipped。

## 手动构建

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DIMAGE_RECOGNITION_REQUIRE_OCR=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

Windows 手动命令还需提供 MSYS2 CMAKE_PREFIX_PATH 和编译器，推荐用现有 PowerShell 脚本。Linux 设置 TESSDATA_PREFIX 为直接包含 eng.traineddata 的目录，例如 /usr/share/tesseract-ocr/5/tessdata。当前旧路径定位逻辑不会自动搜索 Linux 系统数据目录。

纯核心调试构建：

```bash
cmake -S . -B build-debug-core -G Ninja -DCMAKE_BUILD_TYPE=Debug -DIMAGE_RECOGNITION_BUILD_GUI=OFF -DIMAGE_RECOGNITION_REQUIRE_OCR=ON
cmake --build build-debug-core --parallel 4
ctest --test-dir build-debug-core --output-on-failure
```

无 OCR 构建用独立 build-no-ocr 目录并传 -DIMAGE_RECOGNITION_ENABLE_OCR=OFF；不要同时要求 REQUIRE_OCR=ON。

## 各层检查

| 层次 | 测试 | 判定 |
| --- | --- | --- |
| 旧单元 | model_builder_v083_test | 原 3 项：缺失中段推断、小写标签、2a:a 分段 |
| 模型契约 | model_contract_test | 9 组：支持/拒绝表达式、缺 OCR、共同作用点、正长度区间、尺寸推断正反例、远处支座、完整公式、空数据和无效原始拓扑 |
| Release 机制 | checks_active_in_release | 故意使 CHECK(false) 失败；CTest WILL_FAIL 要求确实返回失败，防止检查被 NDEBUG 去掉 |
| 视觉契约 | vision_contract_test | 空输入；独立生成水平线的灰度、BGR、BGRA；不虚构支座/荷载；不修改输入矩阵 |
| 质量门槛机制 | quality_gate_contract | 已知问题例外必须同时匹配 case、字段和值；其他差异被拒绝 |
| 基础设施 | infrastructure_test | 原始资源哈希、空流程输入、空白图、损坏 OCR 模型、分步 JSON、中文文件名、未知单位、写失败 |
| CLI | cli_contract_test | 真实读图/写 JSON/PNG、中文路径、要求 OCR、错误码、拒绝覆盖输入 |
| GUI 启动 | gui_smoke_test | Qt offscreen 启动窗口、版本标题和初始按钮状态；不代表完整人工界面验收 |
| 候选重放 | fixture_replay_test ×8 | 读取历史四份和本环境原版四份 JSON 的原始候选；重新构建并比较完整 model_draft（绝对数值容差 1e-4），不调用 OCR |
| 真实端到端 | pipeline_regression_test ×4 | 原图→共享流程→JSON；引用合法、像素几何容差 2px；人工标注关键语义；新错误失败，已知错误写入报告 |
| 同环境严格 | regression.exact ×4 | 可选；全部 JSON 数值/文本零容差比较原版本环境快照；不适合默认跨 Tesseract/模型文件/平台使用 |

默认 GUI 构建有 20 个 CTest 入口；开启严格对比时为 24 个。CTest 入口数不是识别正确率，也不是最底层断言数量。无 GUI 构建少一个 GUI 启动入口。

严格模式：`-DIMAGE_RECOGNITION_STRICT_REFERENCE=ON`。仅在与 tests/reference/v083-linux/environment.json 对应的环境做完整快照比较，不能在 Windows 因评分不同失败后覆盖旧快照。跨环境默认运行语义、几何与候选重放检查。

## 三类参考资料

- `baseline/v0.8.3/`：用户过去运行的机器草案，只读；`tests/baseline_sha256.json` 检查原图和历史输出未被修改。
- `tests/reference/v083-linux/`：本次未改算法的原版在 Linux 的机器草案，含引擎版本和模型哈希。也是机器输出，不能当真值。
- `tests/annotations/`：独立转录的人工参考；仍待用户最终确认。a 的坐标系数仅用于解释参考结构，没有转换进求解模型。

`tests/known_issues.json` 记录 OCR-001～004。端到端报告 `build/test-results/<sample>/quality.json` 列出 expected、actual、known_defects、unexpected_mismatches。正确恢复旧缺失是改善；未登记的新差异使测试失败。任何修改例外都需要证据与人工审查，程序不会自动学习或更新答案。

## 增加回归样本

1. 保留新的独立原图，记录来源与允许使用范围；不要替换现有样本。
2. 人工写清坐标/符号长度、支座、荷载类型/大小/方向、作用点/区间、连续性和未知项。
3. 新建标注文件并记录图像 SHA-256；不要从识别结果反向生成正确答案。
4. 用 CLI 导出实际结果；对照原图定位差异，决定修复还是记录有证据的已知缺陷。
5. 再注册 CTest。识别生产代码不引用样例文件名、标注或已知问题清单。

当前尚无独立真实教材图扩展集、目标机实测、完整 GUI 点击回归、性能指标、正式模型/求解器验收和云端 CI 执行记录。测试框架已经能在本地重复运行，不声称这些未做的验证已完成。
