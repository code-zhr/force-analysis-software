# V0.8.4 构建、基线与回归验证记录

日期：2026-11-29。识别基线：V0.8.3；应用开发版本：V0.8.4。生产代码检查点：`e4b17b0b12faf545c494026e33c7c19a0ddaf45d`。原版导入提交：`390eff9`；A 检查点：`ef0f343`。

## 1. 已完成、已验证与未验证

| 工作 | 状态 | 证据/限制 |
| --- | --- | --- |
| 根 AGENTS/HANDOFF/README、全部当前源码、历史版本文档与构建配置审查 | 完成 | 架构报告与原版/当前函数索引 |
| 四原图、四份历史 JSON、两份历史 PNG 检查 | 完成 | 原图尺寸/标注、JSON 引用和完整模型重放、资源 SHA-256。02/03 原历史 PNG 不在包中 |
| 原版原始 CMake 构建 | 已尝试，失败 | 初始缺 CMake；补齐真实依赖后，Linux 未发现 Tesseract CMake config，走无 OCR 路径并因未保护的 tesseract 类型编译失败 |
| 原版启用真实 OCR 的源码驱动编译/运行 | 通过 | 原始 mainwindow/vision/model 未改；独立驱动显式链接 Tesseract，真实窗口构造、调用一键流程及原 JSON 导出；QApplication offscreen |
| 修复后 Release + OCR，含 GUI/CLI | 通过 | 24/24 CTest，0 失败、0 跳过，含 4 项可选完整 JSON 严格对比 |
| 修复后 Release，无 OCR，含 GUI/CLI | 通过其可用功能 | 20 个入口，16 通过，4 个 OCR 端到端明确跳过；不作为 OCR 验证 |
| Debug，关闭 GUI，启用 OCR | 通过 | 19/19 CTest，0 失败、0 跳过；证明流程/导出/CLI 不要求 Widgets |
| 四图重构前后同环境对比 | 通过 | 完整 JSON 零数值容差相同，最终预览逐像素相同；refactor_comparison.json |
| 旧候选重放 | 通过 | 历史四份、本环境原版四份 JSON，共 8 项重放，完整 model_draft 比较 |
| 初步人工参考 | 已建立 | 独立转录原图/交接第5节；仍待用户最终确认，不是已确认工程输入 |
| Windows/MSYS2 UCRT64/OpenCV5 | 未验证 | 当前环境是 Linux，没有执行 Windows 编译和本机 GUI 操作 |
| 更新的 PowerShell 脚本 | 仅静态检查 | 已保留 BOM、参数数组和旧环境设置；未在 PowerShell 上运行 |
| GUI 人工点击/文件对话框/保存视觉一致性 | 未完整验证 | 只有启动 smoke、共享流程/导出和原版驱动；GUI 保存最终草案叠加图不一致是已登记旧问题 |
| 独立真实教材图泛化、复杂杆系、性能、正式模型与求解器 | 未实施/未验证 | 新增的是独立生成的基础几何测试，不能替代真实扩展集 |

## 2. 环境和依赖

| 项目 | 实际值 |
| --- | --- |
| 平台 | Debian Linux x86_64 |
| 编译器 | GCC 14.2.0 |
| CMake / Ninja | 3.31.6 / 1.12.1 |
| Qt | 6.8.2 |
| OpenCV | 4.10.0 |
| Tesseract | 5.5.0 |
| eng.traineddata | SHA-256 `7d4322bd2a7749724879683fc3912cb542f19906c83bcc1a52132556427170b2` |
| 数据目录 | /usr/share/tesseract-ocr/5/tessdata |
| GUI 检查 | Qt offscreen 插件，无目标 Windows 桌面交互 |

初始只有编译器和 Tesseract 运行程序，缺开发工具及头文件。为完成真实编译，在工作目录下载并解出 Debian 快照中的现有依赖开发包，使用已存在的真实系统动态库。没有使用 OpenCV 接口桩，没有将这些依赖二进制塞进交付源码包，也没有安装新识别框架。CMake/库的本地前缀由开发环境变量提供，不写死在项目 CMake 中。

原版 CMake 只支持本次环境没有提供的 Tesseract CONFIG 发现路线；新增 pkg-config 路线查找的是同一个本地 Tesseract。MSYS2 的 OpenMP/CURL 先加载逻辑继续保留。

## 3. 主要命令及阶段结果

在本工作环境中先设置了 PATH、LD_LIBRARY_PATH、CMAKE_PREFIX_PATH、PKG_CONFIG_PATH/PKG_CONFIG_SYSROOT_DIR，并设置 TESSDATA_PREFIX、QT_PLUGIN_PATH 和 QT_QPA_PLATFORM=offscreen；这些是该临时开发前缀的环境配置，用户的 MSYS2 脚本不需要复制 Linux 路径。

```bash
# 原版：最初 command not found；准备开发依赖后配置成功，但无 OCR 编译失败。
cmake -S <v083-pristine> -B <build-v083-original> -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build <build-v083-original> --parallel 4

# A 检查点及当前 Release 无 OCR。
cmake -S . -B build-no-ocr -G Ninja -DCMAKE_BUILD_TYPE=Release -DIMAGE_RECOGNITION_ENABLE_OCR=OFF -DIMAGE_RECOGNITION_STRICT_REFERENCE=OFF
cmake --build build-no-ocr --parallel 4
ctest --test-dir build-no-ocr --output-on-failure --output-junit results.xml

# 当前 Release，要求 OCR；另启用本环境原版快照严格比较。
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DIMAGE_RECOGNITION_REQUIRE_OCR=ON -DIMAGE_RECOGNITION_STRICT_REFERENCE=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure --output-junit results.xml

# 当前 Debug，无 GUI，要求 OCR。
cmake -S . -B build-debug-core -G Ninja -DCMAKE_BUILD_TYPE=Debug -DIMAGE_RECOGNITION_BUILD_GUI=OFF -DIMAGE_RECOGNITION_REQUIRE_OCR=ON
cmake --build build-debug-core --parallel 4
ctest --test-dir build-debug-core --output-on-failure --output-junit results.xml
```

“原版源码驱动”单独编译了原始窗口、视觉、模型实现，使用 GCC 的 -fno-access-control 仅允许测试驱动访问原私有入口，未改变识别实现。此选项没有进入生产 CMake。驱动文本、原始 OCR 日志和引擎环境保存在 `docs/validation/2026-11-29/`，原始输出在 `tests/reference/v083-linux/`。不能把这一自建驱动说成原始 CMake 配置本身已经成功。

过程中还遇到两项已定位问题：

- 本地开发前缀缺 libarchive 开发链接文件，OCR 构建第一次链接失败；补齐 Tesseract 已声明的依赖后通过，没有改识别代码规避链接。
- 独立合成线段测试最初将处理后端点限制得过紧。实际三个通道格式均为 (26,60)→(218,60)，原绘图中心线为 (25,60)→(215,60)；平滑、线宽和偶数形态学核锚点会造成少量像素偏移。测试明确采用 ≤4px 的合成栅格端点容差；未修改算法。四图与历史关键点的回归容差仍为 2px，同环境全快照仍为零容差。

## 4. 四图结果及缺陷

| 样例 | 节点/杆段 | 支座/荷载数 | 与历史输出的主要差异 | 重构对同环境原版 |
| --- | --- | --- | --- | --- |
| 01 | 3 / 2，a、3*a | 2 / 2 | OCR 评分变化；关键语义保持 | 完整 JSON 与预览一致 |
| 02 | 4 / 3，a、a、a | 2 / 3 | 原缺失 C 标签在本环境识别出；OCR 文字 ID/评分有变化 | 完整 JSON 与预览一致 |
| 03 | 4 / 3，a、a、a | 2 / 3 | 中段仍是 0.45 等长推断；C 仍缺失；力偶 q*a^2 变为 q*a | 完整 JSON 与预览一致 |
| 04 | 3 / 2，2*a、a | 1 / 2 | 原空力偶表达式在本环境恢复 q*a^2 | 完整 JSON 与预览一致 |

本环境没有新增未登记的质量差异；sample03 存在两个已知错误（OCR-002 标签、OCR-004 指数）。测试报告保持 expected 与 actual，未把 q*a 当成正确的力偶大小。历史 OCR-001/003 在本环境恰好恢复，也没有因此修改人工答案。

## 5. 修改文件与目的

| 范围 | 修改目的 |
| --- | --- |
| CMakeLists.txt | 静态核心、可选 GUI/强制 OCR、pkg-config、CTest 与严格快照开关 |
| src/vision.cpp | 只修 OCR 条件编译及无 OCR 未使用参数；识别阈值、规则不变 |
| src/mainwindow.cpp | 一键流程和 JSON 委托给共享模块；窗口标题 0.8.4；移除已转移的导出辅助函数 |
| src/application/* | 共享识别顺序和最终预览 |
| src/infrastructure/* | 原 JSON 契约组装与原子文件提交 |
| src/cli/main.cpp | 无 GUI 的读图、识别、JSON/PNG 输出与错误码 |
| tests/* | Release 有效检查、模型/视觉/基础设施/CLI/GUI、8 组重放、4 图质量与可选严格对比、人工参考/已知问题/只读哈希 |
| build_and_run.ps1 | 默认编译并测试再启动；NoLaunch/RequireOcr/SkipTests 参数 |
| tools/architecture_inventory.py | 可重复生成具名函数和直接调用索引；仅开发辅助，不参与识别 |
| 根文档、docs、history | 审查、当前状态、操作说明、验证证据与 Git 回退资料 |

`src/model.cpp`、`src/model.h`、`src/vision.h`、`src/mainwindow.h` 与原版字节一致；原图与历史输出未改。哈希证据见 source_immutability.json 与 tests/baseline_sha256.json。

## 6. 验证证据文件

`docs/validation/2026-11-29/` 中包含：

- 三种构建的 CTest JUnit XML、逐测试状态 test_summary.json；XML 的时间戳是执行环境原始记录；
- 四张图各自的 quality.json、完整同环境比较 refactor_comparison.json；
- 本次四张最终预览 PNG（previews/，不是缺失的历史 PNG）；
- 原版驱动文本、运行日志、引擎/模型哈希；
- 未修改核心文件的 SHA-256 对比。

后续目标机验收按 START_HERE.md 执行。出现新失败时先保存完整日志和输出，不覆盖 baseline，也不要通过扩大例外清单让它变绿。
