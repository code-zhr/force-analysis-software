> 历史记录：本文件记录最初 V0.1 整合版的交付验证，不代表当前 V0.1.3 已完成 C++ 编译。当前三引擎融合的实现、规则与验证边界请查看 `DUAL_ENGINE_FUSION_V1.md`、`V0.1.3_RELEASE_NOTES.md` 和 `verification/v013_cpp_validation_status.md`。

# 内力图软件整合版 V0.1：交付与验证记录

日期：2026-12-02（北京时间）。交付为源码工程，不含 Windows 可执行文件、第三方开发库、Python 虚拟环境或模型权重。

## 交付结果

已接通单根近似水平梁的本地流程：选择图片 → 文字及几何候选识别 → 人工核对和修改 → 生成 RodStudio 项目 → 编辑与内力计算。

本次以可读取的 ImageRecognition V0.8.4 Architecture Baseline、VLM_Test V0.3.1 Checked Source 和 RodStudioCpp v0.18.0 源码为基础，新增独立整合工程。
没有取得用户电脑 `RodStudioCppBuild` 中可能更新的源码，不能声称这份包包含该目录的所有后续修改。

启动方法和操作步骤见 `00_START_HERE.md`。

## 实现内容

| 功能 | 本次行为 |
|---|---|
| 统一构建 | 根 CMake 分别编译两个 C++ 组件；可执行文件放在同一 bin 目录；不混合两个组件的 Model/MainWindow 类型 |
| 图片入口 | RodStudio 的“从图片建立模型”按钮及 Ctrl+I |
| 两种本地文字识别方式 | 现有 Tesseract 快速模式；V0.3 PaddleOCR + 本机 Qwen 模式，复用用户原虚拟环境 |
| V0.3 单图接口 | 新增 recognize_one.py；原 main.py、run_v03.py、既有模型适配器及配置保持原始字节 |
| OCR 接回草案 | recognition_cli 的 --ocr-json 接收单图文字记录，核对源图 SHA-256 和图像尺寸后重新构建草案；不再只停留在文字中间结果 |
| 有争议的文字 | review_needed 和失败区域不进入已接受文字候选；完整原文、两个引擎结果和状态保存在核对记录中，并提供可读证据页 |
| 核对与修改 | 可修改各段杆长、支座和固定端墙面、内铰属性、荷载类型/大小/方向/作用对象/局部区间；可排除误检或补充漏识别荷载 |
| 符号与单位 | 支持全部数值杆长，或同一长度参数的一次倍数；数值单位 m、kN、kN/m、kN·m 由用户对照原图确认 |
| 荷载转换 | 统一正负方向；等式取右侧值；跨段均布荷载按实际区间拆分，避免每段都错误施加全跨荷载 |
| 确认状态 | 未勾选核对不能导入；修改表格或方向后取消原确认；缺少长度、荷载大小、方向或有效引用则拒绝生成模型 |
| 几何连接 | 默认连续节点；不把荷载分段点自动变成内铰；内铰上的力偶必须明确一侧杆端 |
| 结果留存 | 保存原图副本、草案、原始 OCR 证据、人工核对记录、RodStudio 模型；JSON 使用原子提交；复制后校验源图哈希 |
| 状态管理 | 异步子进程、运行输出、停止按钮；失败不会启用旧结果的导入；原图与识别标记可切换，预览适应窗口 |
| 编辑器接入 | 导入后更新画布和属性，保留撤销、重做、保存以及原有反力/轴力/剪力/弯矩功能 |
| 暂存隔离 | 整合版应用标识 RodStudioLocalSuite，避免复用原 RodStudioCpp 的暂存文件 |

## 验证结果

环境：Linux x86_64，GCC 14.2、CMake 3.31.6、Ninja 1.12.1、Qt 6.8.2、OpenCV 4.10.0、Tesseract 5.5.0。
Python 3.12.16、Pillow 13.0.0、NumPy 2.3.5；未安装 PaddlePaddle/PaddleOCR。

| 检查 | 实际结果 | 证据与边界 |
|---|---|---|
| 原识别基线 | 实际编译通过，20/20 CTest 通过 | 使用真实 Qt/OpenCV/Tesseract；4 张样例真实 OCR 在内 |
| 原编辑器基线 | 实际编译通过 | 原配置的 QtTest 动态库缺失；先关闭测试完成原应用构建 |
| 整合 Release 构建 | 通过 | RodStudio、recognition_cli、独立 ImageRecognition GUI 及测试目标均编译链接；新增代码编译日志无警告 |
| 最终 CTest | 35/35 通过，0 跳过 | 20 个识别入口 + 12 个原编辑器模型/求解器入口 + 3 个新增整合入口 |
| 新模型转换 | 8 组场景通过，纳入 CTest | 未确认拒绝、未知参数、混合单位、符号尺度、区间、符号、重放和非法引用；Release 下检查不依赖 assert |
| 部分均布荷载平衡 | 通过 | 合成两段梁 a/3a，局部范围 [0.5,1]/[0,0.5]；取 a=2、q=3，符号反力计算为 7.5、4.5，与手算一致 |
| 四份历史草案 | 核对演练通过 | 缺失项由测试显式补填后生成模型、往返读写和调用符号求解器；不是自动识别准确率验证 |
| 新桌面核对流程 | 通过 | 真实图像及真实 Tesseract 子进程，中文和带空格路径；生成可编辑表格，修改后重新确认，保存重读，调用剪力求解器；反力合力与人工输入的 10 kN 平衡 |
| 子进程失败防旧结果 | 通过 | 使用一个确定失败的本地测试替身；确认不能沿用此前表格导入。该项不是 Paddle/Qwen 真实推理 |
| 新 OCR 接口 | 5/5 Python 检查通过 | 真实调用 C++ CLI，使用合成的 OCR JSON；检查完整证据、争议文字排除、错误哈希/尺寸/边界框拒绝及防覆盖 |
| OCR Python 回归 | 43/43 单元测试通过 | 原有 38 项 + 新单图封装 5 项；模型后端使用模拟，不代表真实模型加载成功 |
| 主窗口启动 | 通过 | 最终版 --fresh --smoke-test，退出 0，offscreen 平台 |
| V0.3 环境检查 | 按预期失败，退出 2 | 明确报告缺 PaddlePaddle/PaddleOCR；没有把检查失败记为成功 |
| 数据保留 | 30 个只读文件字节一致 | 原识别样图/历史 JSON，V0.3 模型源码/提示词/配置/8 张图；见 source_preservation.json |
| PowerShell | 静态检查，未执行 | 新脚本 UTF-8 BOM；使用 MSYS2 绝对路径及参数数组；当前环境没有 PowerShell |

旧版单独依赖 QtTest 的 `interaction_tests` 在本环境未执行；用 `RODSTUDIO_BUILD_INTERACTION_TESTS=OFF` 显式关闭。
新增桌面图片核对测试不依赖 QtTest，并且已执行。Windows 脚本默认仍启用旧交互测试，可用 `-SkipLegacyUiTests` 单独关闭。

桌面测试使用自动设置控件和事件循环，包含真实图像识别和保存/求解；没有人工点击 Windows 原生文件选择框。
`verification/image_import_dialog.png` 是自动测试界面的截图，其中手工修改值是测试输入，不是对应原图的参考答案。

## 命令与记录

在父目录配置并构建，真实本地依赖通过当前环境前缀提供：

```bash
cmake -S . -B build-suite -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DRODSTUDIO_BUILD_INTERACTION_TESTS=OFF
cmake --build build-suite --parallel 4
ctest --test-dir build-suite --output-on-failure
python3 tests/check_cli_bridge.py \
  --root . --cli build-suite/bin/recognition_cli
```

在 VLM_Test 目录：`python3 -m unittest discover -v`；环境检查：`python3 recognize_one.py --check`。
验证日志和源文件保留检查见 `verification/`。源码包另外包含逐文件 SHA-256 清单。

## 主要新增和修改文件

| 路径 | 职责 |
|---|---|
| 根 CMakeLists.txt / build_and_run.ps1 | 统一构建、检查、启动 |
| VLM_Test/recognize_one.py | 单图 OCR，固定本地 Qwen3-VL 2B Instruct，写出含源图哈希的记录 |
| ImageRecognition/src/infrastructure/v03_ocr_import.* | 将已接受 OCR 文本关联到几何/荷载候选；检查图像坐标 |
| ImageRecognition/src/application/recognition_workflow.* | 保留原流程；可改用 V0.3 文本构建草案 |
| ImageRecognition/src/cli/main.cpp | --ocr-json、图像身份检查、保留完整 OCR 证据 |
| RodStudioCpp/src/imageimportmodel.* | 识别草案、人工核对数据、RodStudio 计算模型之间的转换和约束 |
| RodStudioCpp/src/imageimportdialog.* | 本地识别子进程、原图/叠加预览、核对表格和保存 |
| RodStudioCpp/src/window.* / main.cpp | 图片入口、编辑器装载、独立暂存标识 |
| tests/ 与 VLM_Test/test_single_image_bridge.py | 转换、桌面、OCR 封装及跨进程检查 |

## 仍需目标机验证与后续边界

1. Windows/MSYS2 UCRT64/OpenCV5 的实际编译与界面操作、Qt 插件及 DLL 加载。
2. 用户原 `.venv` 的 Paddle/PaddleOCR DLL 和模型缓存加载，以及本机 Ollama 中 qwen3-vl:2b-instruct 的真实识别、速度与结果。
3. 首次使用的未见图片、非比例绘图的尺寸和荷载区间关联、实际识别准确率；本次没有新增训练或调整阈值来提高准确率。
4. 自动导入当前仅为单根水平梁；多杆、斜梁、内铰的自动视觉识别尚未实现。编辑器可继续手动建立和修改这些结构。
5. 现有草案组装仍只自动解释一部分符号表达式，复杂公式可能需要在表格补填。未提供的量不会由程序补造。
6. 本次未与用户电脑上可能更新的 RodStudioCppBuild 源码合并；请在独立目录试运行本包。

源码已打通可运行的首版整合流程；本报告不将接口模拟、手工补值或打包成功描述为真实 Paddle/Qwen 识别成功或产品识别准确率。
