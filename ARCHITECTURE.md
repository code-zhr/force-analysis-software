# 架构与数据流

> 本文梳理 RodStudio 图片识别版 V0.1.3 的三组件架构、端到端数据流、融合算法与构建系统，供理解与二次开发使用。

## 1. 总览

三个独立项目由根 `CMakeLists.txt` 编排，编译为相互独立的库/可执行文件，避免两个 C++ 组件的 `Model` / `MainWindow` 类型冲突：

```
                    ┌───────────────────────── 根 CMakeLists.txt ─────────────────────────┐
                    │  project(RodStudio 0.1.3)   RODSTUDIO_ENABLE_IMAGE_IMPORT=ON        │
                    └───────────────┬──────────────────────────┬──────────────────────────┘
                                    │                          │
        ┌───────────────────────────▼───────┐   ┌──────────────▼──────────────────────────┐
        │  ImageRecognition (C++)           │   │  RodStudioCpp (C++)                     │
        │  recognition_core  (静态库)        │   │  rodmodel      (静态库)                 │
        │  recognition_cli   (可执行)        │   │  rodimageimport(静态库)                 │
        │  ImageRecognition  (GUI, 可选)     │   │  RodStudioCpp  (GUI 主程序)             │
        └───────────────┬───────────────────┘   └──────────────┬──────────────────────────┘
                        │                                      │
                        │  recognition_cli (子进程)             │  imageimportdialog (QProcess)
                        └──────────────► 图片识别 ◄─────────────┘
                                                                      ▲
                                                          recognize_one.py (子进程)
                                                          Python · PaddleOCR + Qwen
                                                          ── VLM_Test 组件 ──
```

- 根 CMake 通过 `CMAKE_RUNTIME_OUTPUT_DIRECTORY` 把所有可执行文件统一输出到 `build-image-edition/bin`。
- `RodStudioCpp` 依赖 `recognition_cli` 构建（`add_dependencies`），运行时以子进程方式调用它。
- Python 侧的 `recognize_one.py` 也由 RodStudio 以子进程方式调用，复用用户已有的 Python 虚拟环境。

## 2. 端到端数据流

一次「多引擎融合」识别的完整调用链：

```
RodStudioCpp (imageimportdialog.cpp)
  │  用户选择图片 + 选择「多引擎融合」模式
  │
  ├─(1) 异步启动 Python 子进程
  │      recognize_one.py --image <图> --output <ocr_v03.json>
  │        └─ V03Pipeline: PaddleOCR 检测/识别 + 本地 Qwen3-VL 校对
  │           写出含 source_sha256 / 图像尺寸 / 区域边界框的 V0.3 记录
  │
  ├─(2) 同时运行 C++ Tesseract OCR（RecognitionWorkflow 内部）
  │
  ├─(3) 启动 recognition_cli --ocr-json <ocr_v03.json> --fuse-ocr
  │      ├─ 校验原图 SHA-256 与图像尺寸（防错图/防篡改）
  │      ├─ fuseDualEngineOcr(): Tesseract 候选与 V0.3 区域按边界框空间匹配
  │      └─ 输出 dual_engine_fusion 证据 + 允许进入草案的候选
  │
  ├─(4) 构建识别草案 recognition.json（杆长/节点支座/荷载）
  │
  ├─(5) 人工核对（imageimportmodel / 表格编辑）
  │      确认后生成 reviewed_model.json → 转换为 RodStudio Model
  │
  └─(6) 导入编辑器，更新画布与属性，可继续编辑、保存、求解内力图
```

结果留存在 `文档\RodStudio\识别记录\<日期时间>_<编号>\`：

| 文件 | 内容 |
|---|---|
| `recognition.json` | 识别草案 |
| `ocr_v03.json` | V0.3 模式的文字记录与裁剪图（仅 V0.3/融合模式） |
| `review_session.json` | 原始证据、人工修改、排除候选、确认时间 |
| `reviewed_model.json` | 可直接用 RodStudio「打开 JSON」继续编辑的模型 |

## 3. 各组件内部结构

### 3.1 ImageRecognition（C++）

```
src/
├── vision.{h,cpp}                    # 视觉几何检测：梁、节点、支座、箭头/荷载
├── model.{h,cpp}                     # 检测结果与模型草案数据结构
├── application/recognition_workflow.* # 识别流程编排（可切换 Tesseract / V0.3 / 融合）
├── infrastructure/
│   ├── result_json.*                 # 结果导出（含引擎来源、融合状态、理由）
│   ├── v03_ocr_import.*              # 把已接受 OCR 文本关联到几何/荷载候选
│   └── dual_engine_fusion.*          # 三路文字候选的空间匹配与保守融合
├── cli/main.cpp                      # recognition_cli：--ocr-json / --fuse-ocr
└── mainwindow.*                      # 独立 ImageRecognition GUI（可选构建）
```

关键库：`recognition_core`（静态库，被 CLI 与 GUI 共用）。

### 3.2 VLM_Test（Python）

```
recognize_one.py      # 单图桥接入口（桌面端实际调用的就是它）
main.py / run_v03.py  # 独立批处理入口（保持原始字节，不改）
models/
├── ocr_pipeline.py          # V03Pipeline 编排
├── paddle_text_detector.py  # PaddleOCR 检测
├── paddle_text_recognizer.py# PaddleOCR 识别
├── ollama_client.py         # 本机 Qwen3-VL 客户端（http://127.0.0.1:11434）
└── detection_postprocess.py # 检测后处理
config/config_v03.json       # 配置（固定 qwen3-vl:2b-instruct）
prompts/                     # Qwen 提示词（只读）
```

### 3.3 RodStudioCpp（C++）

```
src/
├── model.{h,cpp}               # 结构模型（节点/杆件/荷载/约束）
├── expression.* / symbolic.*   # 表达式求值 + 符号有理数/多项式
├── shear.* / moment.* / freebody.* / axial（图表） # 内力求解与图表
├── structuretools.*            # 结构工具（反力等）
├── imageimportmodel.*          # 识别草案 ↔ RodStudio Model 的转换与约束
├── imageimportdialog.*         # 图片导入核对窗口（子进程、预览、表格、证据页）
├── window.* / canvas.* / ...   # 编辑器界面
└── main.cpp                    # 入口（RODSTUDIO_ENABLE_IMAGE_IMPORT 开关）
```

关键库：`rodmodel`（模型/求解器）、`rodimageimport`（图片导入）。

## 4. 多引擎融合算法

融合发生在 `ImageRecognition/src/infrastructure/dual_engine_fusion.cpp` 的 `fuseDualEngineOcr()`：

1. **空间匹配**：把 Tesseract 候选与 V0.3 文字区域按边界框位置一对一匹配（重叠/距离阈值）；
2. **规范化比较**：对候选文本做规范化（仅用于比较，不覆盖原文）；
3. **投票分类**：

| 比较结果 | 处理 |
|---|---|
| ≥2 个来源规范化后完全一致，且无异议 | `agreement` 一致候选 |
| 3 个来源中 2 个一致 | `majority_agreement` 多数一致（保留异议来源） |
| 公式部分一致（如 `qa` vs `qa²`） | `partial_support_review` 不自动选定 |
| 来源互相冲突 | `conflict_review` 保留所有读数，不自动择一 |
| 仅 1 个来源有效 | `single_engine_review`；V0.3 已接受项与 Tesseract 候选可进草案候选 |
| Tesseract 在 V0.3 检测框外发现文字 | 记录到 `unmatched_tesseract` 作为补漏提示 |

要点：这是**保守的候选融合**，不是统计置信度；只融合文字候选，不融合支座/梁/箭头的视觉几何检测。Qwen 不提供可校准置信度，不伪造概率，候选置信度沿用 Paddle/Tesseract 真实分数。

## 5. 构建系统

- 根 `CMakeLists.txt`：`RODSTUDIO_ENABLE_IMAGE_IMPORT=ON`（默认）时加入 `ImageRecognition` 子目录与 `rodimageimport` 库、整合测试。
- `ImageRecognition/CMakeLists.txt`：开关 `IMAGE_RECOGNITION_BUILD_GUI` / `IMAGE_RECOGNITION_ENABLE_OCR` / `IMAGE_RECOGNITION_REQUIRE_OCR` / `IMAGE_RECOGNITION_STRICT_REFERENCE`。
- `RodStudioCpp/CMakeLists.txt`：开关 `RODSTUDIO_ENABLE_IMAGE_IMPORT` / `RODSTUDIO_BUILD_INTERACTION_TESTS`（旧 QtTest 交互测试）。
- `build_and_run.ps1`：定位 MSYS2 UCRT64 工具链 → 配置 → 编译 → CTest → 启动。

## 6. 版本演进线索

| 版本 | 说明 |
|---|---|
| V0.1.0 | 首版整合：图片 → 识别 → 核对 → 导入 → 求解打通（见 `INTEGRATION_REPORT.md`） |
| V0.1.1 | 定向修复：交互测试数字 `1` 误判、canvas 临时对象、字体回退 |
| V0.1.2 | 环境封装与界面简化：隐藏路径输入、独立环境设置、Python 路径优先级 |
| V0.1.3 | 多引擎文字识别融合（Tesseract + PaddleOCR + Qwen） |

各组件自身还有更早的版本历史（`ImageRecognition/docs/*_CHANGELOG.md`、`VLM_Test/CHANGELOG.md`、`RodStudioCpp/README.md`），此处只列整合版的脉络。
