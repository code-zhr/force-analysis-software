> 当前开发已推进至 V0.8.4 架构与测试基线；原始交接内容保留在下方。请结合 [V0.8.4 架构审查](docs/V084_ARCHITECTURE_REVIEW.md)、[验证记录](docs/V084_VALIDATION.md) 和 [START_HERE.md](START_HERE.md) 阅读。Linux 已验证，Windows/MSYS2 待验收。

# 结构力学图片自动识别软件 · 项目交接说明书

**交接版本：V1.0｜代码基线：ImageRecognition V0.8.3｜日期：2026-11-29**

接手对象：Codex / 后续 C++ 开发者。本文根据现有 V0.8.3 源码包、历次开发记录、四张原始测试图和对应 V0.8.3 JSON 编写。现状与目标架构分开描述；本文不代表已完成架构重构或新版本开发。

## 1. 项目目标与边界

项目属于二维杆件内力图软件的上游识别子系统。面向结构力学、材料力学学生，将教材、试卷中的标准结构示意图转换为可编辑、可核对、可计算的模型，最终与 RodStudioCpp 联通，计算支座反力及轴力、剪力、弯矩图。当前优先完成单根近似水平梁，不直接承诺复杂刚架、桁架、斜杆、内铰或任意手绘照片的自动识别。

- 硬性要求：运行时完全本地、无外部 AI API、无需云端识别；保持轻量，优先复用现有 C++ / Qt / OpenCV / Tesseract 技术栈。安装依赖时可以联网，运行识别不需要联网。
- 开发约定：在现有可运行版本上逐步修改，不随意重写；每次只解决一组明确问题，保留旧版本，提供可运行成果、测试记录、编译与启动说明。
- 正确性优先于自动化程度：机器给出候选，用户确认缺失或不可靠信息。不得把像素长度直接当作工程长度，不得凭空补写荷载数值，不得把所有交点当作铰接点。

最终流程：原始图片 → 图像预处理 → 几何/荷载识别与 OCR → 候选关联 → 结构模型草案 → 校核编辑 → 正式模型 → RodStudioCpp 导入与内力计算。

当前里程碑：一键识别和草案 JSON 已可在用户 Windows 环境运行；模型校核、正式模型、求解器接口尚未完成。下一任务应先固定基线并梳理架构，而不是继续盲目调 OCR 参数。

## 2. 开发历史与技术路线

| 版本/阶段 | 工作内容与结果 |
|---|---|
| 早期 Python 原型 | 尝试 YOLOv5 + PyTorch CPU + Tkinter，用户实测对教材图识别能力不足；转向传统视觉与规则，不把现有 YOLO 模型作为主路线。 |
| V0.1 | Qt/C++ 界面、灰度化、二值化、Hough 线段、共线合并、交点、叠加图保存。修复启动脚本。 |
| V0.2–0.3 | 主水平梁、端点、支座位置候选；相邻节点连接与杆件编号。 |
| V0.4–0.6 | 固定铰/滚动/固定端分类；向下均布载荷、竖向集中力、双箭头力偶及初步转向识别。 |
| V0.7–0.7.3 | 引入本地 Tesseract；修复 OpenMP、CURL 导入目标及 std::max 类型冲突。 |
| V0.7.4–0.7.5.3 | 多策略 OCR、局部裁剪、公式拼接、去重、OpenCV 5 geometry 兼容、tessdata 路径修复、平方上标显示与原始文本分离。 |
| V0.8.0 | 一键生成模型草案；关联几何、支座、荷载、OCR；输出模型 JSON。 |
| V0.8.1 | 集中力/力偶位置补节点，重建杆段；均布荷载区间重叠关联；完整公式优先。 |
| V0.8.2 | 同一杆段多尺寸按比例推断内部分界点（如 2a:a），重新分段。 |
| V0.8.3 | 力偶附近局部 OCR、抑制重复公式片段、节点标签大写、相邻等长尺寸低置信度推断及来源标记。 |

技术栈：C++17；Qt6 Widgets（界面）；OpenCV（图像矩阵、几何、形态学、线段检测）；Tesseract（本地英文 OCR）；Qt JSON（序列化）；CMake ≥ 3.20 + Ninja（构建）；Windows + VS Code + MSYS2 UCRT64（用户环境，历史日志 GCC 16.2.0、OpenCV 5.0.0）。CURL 和 OpenMP 是 Tesseract 包的构建依赖，不表示软件需要调用远程 API。

## 3. 当前源码架构（As-is）

基线源码只有 7 个 C++ 文件，约 4,847 行（含头文件）。没有真正独立的 application/domain/infrastructure 目录；不要把目标设计误当成已实现。

| 文件 | 行数 | 实际职责 |
|---|---:|---|
| src/main.cpp | 14 | QApplication 入口、创建窗口 |
| src/mainwindow.h / .cpp | 58 / 1155 | 窗口与状态、按钮事件、识别编排、叠加展示、图片和 JSON 导出 |
| src/vision.h / .cpp | 175 / 2482 | 候选数据类型；预处理、线段交点、梁和支座、荷载、OCR、初始关联、绘图 |
| src/model.h / .cpp | 78 / 885 | 草案数据类型；拓扑重建、节点/尺寸/荷载关联、表达式归一化、警告和叠加绘制 |
| tests/model_builder_v083_test.cpp | — | 三个构造数据回归用例，使用 assert；未注册为 CTest 目标 |
| CMakeLists.txt / build_and_run.ps1 | — | 单一 GUI 构建目标、依赖配置、本地启动 |
| samples/ / docs/ | — | 四张原图、版本说明与历史测试记录 |

调用主线（源代码入口 MainWindow::generateModelDraft）：

```text
originalImage_
  ├─ detectStructureLines(image) -> DetectionResult
  ├─ analyzeMainBeam(image) -> StructureAnalysis
  ├─ analyzeLoads(image, structure) -> LoadAnalysis
  ├─ analyzeStructuralText(image, preview, structure, loads)
  │    -> OcrAnalysis
  └─ buildStructuralModelDraft(structure, loads, ocr)
       -> StructuralModelDraft -> annotateModelDraftOverlay
       -> MainWindow::writeJson / saveResults
```

注意：线段检测结果目前不作为 analyzeMainBeam 的直接参数；主梁识别自己读取原图。OCR 也可能在缺少几何上下文时重新触发梁和荷载识别。模型组装不依赖 Qt 窗口，但通过 vision.h 依赖 OpenCV 类型，同时混有叠加绘制。JSON 写在 MainWindow 内，UI 与编排、序列化耦合较高。以上是重构切入点。

## 4. 当前算法、数据结构与接口

| 模块 | 实现要点 / 定位 |
|---|---|
| 几何识别 | makeBinaryPreview；detectStructureLines：放大、平滑、Canny、HoughLinesP、合并共线段和交点。 |
| 梁与支座 | analyzeMainBeam：水平形态学候选与支座证据评分，基于三角形、底部横线层数、端部斜线边界等规则判断。 |
| 荷载 | analyzeLoads：竖向箭头簇、重复箭头及水平相反箭头，识别均布载荷、竖向集中力、双箭头力偶。方向均为候选。 |
| OCR | analyzeStructuralText：英文模型、字符白名单、多种阈值和去线图、全图与局部 OCR、力偶附近重读、上标检测、合并去重和最近邻初始关联。 |
| 拓扑 | buildStructuralModelDraft：复制几何节点、投影补荷载节点、排序、分段、尺寸比例补点、重新分段、关联标签与尺寸、支座和荷载。 |

核心数据类型（现有）：DetectionResult、StructureAnalysis、LoadAnalysis、OcrAnalysis（vision.h）；ModelDraftNode、ModelDraftMember、ModelDraftSupport、ModelDraftLoad、StructuralModelDraft（model.h）。内部主要以 vector 下标引用对象，-1 表示缺失；导出后用 N1、MB1、SP1、LD1 等 ID 表示草案对象，原始候选 ID 另存。节点重排后必须重新关联，不能混用原始 ID 与草案 ID。

模型组装关键函数：createMembersFromSourceTopology、addDimensionInferredNodes、associateNodeLabels、associateDimensions、inferMissingDimensionsFromEqualPixelSegments、attachSupports、attachLoads。等长推断要求缺失段两侧均是相同 OCR 尺寸，中间及两邻段像素偏差满足 18% 阈值；固定规则评分 0.45，非统计概率。尺寸按比例分段只是推断，非真实尺寸线测量。

表达式目前是有限规则而非通用解析器：symbolicDimensionExpression 支持 a 和整数系数 a；structuralLoadExpression 支持 q、qa、qa2、F=qa、Mc=qa2 等有限组合。rawText、normalizedText、displayText 分别保存原文、机器文本、显示文本；qa2 显示为 qa²，解析为 q*a^2。不要全局将“字母后数字”当平方；需要字符几何或人工确认。等式左侧名称与右侧荷载值未来须分离。

## 5. V0.8.3 实测基线与验收答案

以下从四份 JSON 的 version 字段确认均为 0.8.3。这里的关键点/杆段是供计算分段参考，不等于真实连接节点或内铰。a 为正的长度参数；约定向右、向上及逆时针为正（拟用于正式模型）。人工参考答案来自原图，未经用户最终确认。

| 样例 | 原图人工参考 | V0.8.3 实际结果及缺陷 |
|---|---|---|
| 01 简支梁 | x=0,a,4a；左铰、右滚动；a 至 4a 向下 q；x=a 逆时针 qa²。原图无节点字母。 | 3 个关键点、2 段 a/3a；两支座、荷载表达式、转向和关联基本匹配。 |
| 02 双外伸梁 | A,C,D,B 位于 0,a,2a,3a；C 铰、D 滚动；AC 向下 q；B 向下 qa；D 顺时针 qa²。 | 4 点3段，三个 a 均 OCR；荷载均已关联，完整 M_c=q*a^2 保留；C 标签为空。 |
| 03 组合荷载外伸梁 | A,C,D,B 位于 0,a,2a,3a；A 铰、D 滚动；C 向下 qa 与逆时针 qa²；DB 向下 q。 | 4 点3段；中间 a 为推断（0.45），C 标签为空；力和力偶均关联 N2，均布载荷关联 MB3。 |
| 04 悬臂梁 | A,C,B 位于 0,2a,3a；A 固定；AC 向下 q；B 逆时针 qa²。 | 3 点2段，2*a/a 正确；C 标签已大写；B 力偶位置与转向候选正确，但 normalized_expression 为空。 |

实际像素关键点 x（对应原图，勿用于工程计算）：01=24.25/70/209.5；02=32/105/178/252；03=71/127.5/179/242；04=45/158.333/215。第三张的实际三个像素段为 56.5、51.5、63，说明教材图并不等于精确比例图。

原始图与基线输出已在交接包保存（samples/；baseline/v0.8.3/），以版本字段而非文件名后缀确定版本。原始图、输出叠加图、机器草案 JSON 都不应覆盖。四张图仅用于回归，不代表泛化性能；后续需新增独立图片进行验证。过去 docs/V083_VALIDATION.md 记载 3 项轻量桩模型测试通过；用户随后实际运行导出了上述 4 份 JSON。本次交接未重新编译 Windows GUI，也未独立复跑全部识别算法。

## 6. 已知问题与风险清单

| 优先级 | 问题 | 处理建议 |
|---|---|---|
| P0 | 尚无正式计算模型；像素坐标、physical_length=null、physical_units_known=false | 引入正式模型与单位/符号坐标；无完整参数不得导出计算模型。 |
| P0 | 结构节点、尺寸分界和荷载作用点混为计算分段节点 | 保留几何/物理连接属性，单独标记计算分段；无内铰证据不得释放弯矩。 |
| P0 | 候选数据、UI 和导出耦合；没有自动端到端回归 | 先提取流程和序列化，接入真实依赖的单元测试及批量运行入口。 |
| P0 | 缺少校核编辑与正式确认机制 | 允许增删、修改对象、修订表达式、确认来源和范围；修改后重新验证。 |
| P1 | 第04图力偶公式缺失；第02/03图 C 标签遗漏 | 局部 ROI、文字与几何关联改善；不得仅因是力偶就默认 qa²。 |
| P1 | 尺寸依赖 OCR 与近似像素比例 | 识别尺寸线端点与尺寸链；保留多义候选，不以像素等长替代真实等长。 |
| P1 | 置信度量纲不统一 | OCR 常为 0–100，规则评分常为 0–1；保存来源与评分类型，不直接比较、不称为准确率。 |
| P1 | 叠加图拥挤，原始候选与重建编号易混淆 | 分层开关、属性列表、独立正式模型预览、标签避让。 |
| P2 | 单水平主梁假设；不支持一般斜梁/多杆系/复杂内铰和任意荷载画法 | 当前 MVP 完成后再扩展；对超出范围的图片提示。 |

额外风险：当前模型 warnings 会提示遗漏和关联问题，但不等于完整合法性校验；测试中有 assert，在 Release 下若定义 NDEBUG 会失效。CMake 现有测试源码未自动加入构建。构建依赖曾多次导致编译失败，应固定依赖环境并记录真实版本。

## 7. 推荐目标架构（To-be，待实施）

采用单体桌面程序内的模块化分层，不引入微服务或大型网络框架。依赖方向：UI 调用 Application；Application 组合 Vision、Domain、校核、持久化等接口；Domain 不依赖 Qt/OpenCV/Tesseract 的实现，外部依赖通过适配器进入。数据流不是所有层互相调用。

```text
UI (Qt Widgets) ──> Application (RecognitionWorkflow / ReviewService)
                            │
        ┌───────────────────┼─────────────────────┐
        ▼                   ▼                     ▼
 Vision / OCR adapters   ModelBuilder          Persistence / Export
        │                   │                     │
        └─ candidates ─────> Domain <──────────────┘
                             │
                         Validator
                             │
                      ConfirmedModel -> RodStudio adapter
```

| 模块 | 输入 → 输出 / 职责 |
|---|---|
| ui | 用户操作、视图状态 → 调用服务；不写核心算法。 |
| application | 图片、配置 → 识别流程结果；协调阶段、错误、进度、重算。 |
| vision | 图像 → 线段、支座、荷载、文字等候选（OCR 与几何可独立替换）。 |
| reconstruction | 候选 → 关联结果与 ModelDraft；节点拓扑、尺寸、荷载匹配集中管理。 |
| domain | 草案、确认模型、几何/表达式类型、规则；不依赖外部 GUI。 |
| validation / review | 草案 → 问题列表、编辑与确认状态；复核后生成正式模型。 |
| infrastructure | Qt JSON、文件、OpenCV/Tesseract 适配、日志与配置。 |

目标目录可逐步形成 src/ui、src/application、src/vision、src/reconstruction、src/domain、src/infrastructure；tests/unit、tests/integration、tests/regression；samples 与 baseline 保留。不要一次性移动所有文件；先提取可独立测试的功能，保持现有头文件兼容或逐步替换。

建议首个接口（概念，不是已实现代码）：RecognitionWorkflow::run(image, config) -> RecognitionResult；ModelBuilder::build(candidates) -> ModelDraft；ModelValidator::validate(draft) -> ValidationReport；ReviewService::confirm(editedDraft) -> ConfirmedModel 或错误；ModelSerializer::writeDraft/readDraft；RodStudioExporter::exportModel(confirmedModel)。

## 8. 数据契约与下游接口设计

现有 JSON 根字段：format=rodstudio-image-detection、version、source_image、image_width/height、candidate_lines、candidate_intersections、structure_analysis、ocr_analysis、model_draft 等。model_draft 包含 nodes、members、supports、loads、warnings 及坐标说明。不要把这个识别文件当作 RodStudio 项目文件直接打开。

推荐将三类数据隔离：原始候选证据（像素、OCR 原文、图形区域）、可编辑草案（引用、推断来源、审核状态）、正式力学模型（单位、参数、坐标、连接、荷载）。正式模型设计待确认，以下是字段职责而不是已实现 schema。

| 对象 | 关键字段/规则 |
|---|---|
| Node | 稳定 ID、工程/符号坐标、连接属性；普通连续点≠内铰。 |
| Member | 起终节点 ID、所属物理杆件、长度/几何；分段不改变刚接关系。 |
| Support | 节点、类型、约束方向/转动；滚动支座法向明确。 |
| Load | 类型、表达式、方向或分量、节点/杆件局部坐标；均布载荷存起止位置。 |
| Dimension | 两端定位、长度表达式、来源和确认状态；允许跨多个段。 |
| Evidence / Review | 源图位置、候选 ID、原文、评分类型、来源、是否确认。 |

正式模型须明确 x 向右、y 向上，逆时针力偶为正；输入图像 y 向下必须转换。a 等符号长度应保留，单根水平梁可用累积尺寸得到 0、a、2a 等坐标；未知维度仍未知，不能默认设为 1m。若用户选择统一长度参数 a，坐标可保存为 a 的系数；数值求解若需要再由用户提供参考值。

已可参照的下游源码：RodStudioCpp_v0.18.0_templates_snap_rectangle_source(1).zip（不保证这是用户最新版本）。其 src/model.h 定义 Model、Node、Member、Load、fromJson/toJson；节点含 hinge、support、supportDirection；杆件 a/b 为节点 ID；Load 含 nodeId/memberId、t/start/end、fx/fy/qx/qy/mz 与表达式。examples/length_uniform.json 为 schema=rod-studio、version=5 的历史示例，lengthParameter=a，坐标为系数，均布 qy=-q。当前实际读写版本及类型名称需以用户最新下游源码为准。适配器须检查符号表达式（例如只取 F=q*a 的右侧 q*a），力偶符号、分布区间、节点连续性与单位；不得凭识别置信度自动确认模型。

## 9. 测试体系与验收策略

第一步建立可重复基线：保留四张原图及 V0.8.3 输出；把第5节的人工参考变成独立标注（ground truth），与机器输出分开。允许像素坐标容差，但符号尺寸、类型、方向、关联和连续性须逐项比较。对第04图已知缺失和第03图推断设明确预期，不把它们误记为完整识别成功。

| 测试层次 | 用例及验收 |
|---|---|
| 单元 | 投影/容差/去重、表达式解析、上标与下标、区间重叠（端点接触不算正长度重叠）、尺寸推断的正反例、ID 引用合法性。 |
| 集成 | 原始图 → 识别各阶段 → 模型草案 → JSON；无需点击 GUI，支持失败诊断。 |
| 回归 | 四图每次跑；关键点、分段、支座、力/力偶/均布荷载、符号长度和方向分别比较；基线不得退化。 |
| 异常/泛化 | OCR 模型缺失、空图/低清图、未标注尺寸、重复标签、非比例图、不支持的斜梁与多杆系；增加独立样本，不对文件名硬编码。 |
| 下游验收 | 人工确认模型导入后，对四个静定结构用平衡方程手算支座反力、分段剪力/弯矩；检查连续性、跳跃与载荷总量，确认符号约定。 |

现有 tests/model_builder_v083_test.cpp 含缺失中段 a 推断、c→C、2a:a 分段三个用例；应以真实 OpenCV 构建独立测试目标，确保断言不会被 Release 关闭，并注册 CTest。测试报告记录提交号、环境、命令、预期/实际、失败原因；未执行须写“未验证”，不可用打包成功代替编译成功。

## 10. 后续开发计划与阶段交付

版本号为建议，可由 Codex 接手时结合实际代码调整。每阶段完成可运行小版本；首先建立基线，再改变代码。

| 阶段 | 工作重点 | 交付 / 退出标准 |
|---|---|---|
| V0.8.4-A | 基线与架构审查 | 源码盘点、依赖图、真实编译、四样例基线报告、测试入口；不改算法。 |
| V0.8.4-B | 小步重构 | 抽离 RecognitionWorkflow 与 JSON 序列化；保持旧输出兼容；四图关键结果不退化。 |
| V0.8.5 | 数据契约、结构理解 | 草案/正式模型分离，稳定 ID、计算分段类型、尺寸与荷载关联、校验报告；明确未知状态。 |
| V0.9 | 人工校核与正式模型 | 对照原图、按类显示、添加/删除/修改节点支座荷载尺寸，确认后生成正式模型；能补齐第04图漏掉的力偶大小。 |
| V0.9.x | 识别质量增强 | 尺寸界线、局部公式 OCR、节点文字补读，扩大独立测试集；以测试结果决定是否需要轻量专用模型。 |
| V1.0 | 下游联通 | 与最新 RodStudioCpp schema 适配，导入、计算反力和内力图，与手算结果一致。 |
| 后续 | 多杆结构与复杂图 | 斜杆、刚架、桁架、内铰、更多方向载荷；另建数据集和算法，非当前任务。 |

优先级决定：把人工可校核、可导出的闭环置于追求 OCR 满分之前。在基线确认之前不改变识别阈值、不引入新框架、不直接合并两个软件。

## 11. 本地运行与历史故障处理

用户现有工作环境：Windows、VS Code PowerShell、C:\msys64\ucrt64。解压后应进入实际包含 CMakeLists.txt 和 build_and_run.ps1 的目录（注意不要多套一层文件夹）。若用户安装路径不同，使用脚本的 -MSYS2Root 参数。

```powershell
cd "D:\ImageRecognition_V0.8.3"
Test-Path .\CMakeLists.txt
powershell -NoProfile -ExecutionPolicy Bypass -File .\build_and_run.ps1
```

已有脚本会切换到项目根目录、设置 PATH/TESSDATA_PREFIX、使用 Ninja 配置 build、编译并启动 build\ImageRecognition.exe。正常日志应出现 Tesseract found: local OCR is enabled（若 OCR 可用）、Configuring done、Generating done，最终实际启动 GUI。依赖未装时应根据实际日志处理，避免盲目升级全部包。

```powershell
$env:Path = "C:\msys64\ucrt64\bin;" + $env:Path
$env:TESSDATA_PREFIX = "C:\msys64\ucrt64\share\tessdata"
Test-Path "$env:TESSDATA_PREFIX\eng.traineddata"
tesseract --list-langs
```

历史故障：脚本找不到（检查目录）；PowerShell 字符串解析错误（保留原脚本的参数数组与编码）；OpenMP::OpenMP_CXX、CURL::libcurl_shared 缺失（先加载依赖）；std::max(int,double)（统一数值类型）；OpenCV 5 boundingRect/contourArea（geometry 头文件与链接）；已安装 eng 仍找不到（明确 tessdata 路径）。OCR 英文包如确实缺失，MSYS2 UCRT64 中执行：

```bash
pacman -S mingw-w64-ucrt-x86_64-tesseract-ocr mingw-w64-ucrt-x86_64-tesseract-data-eng
```

## 12. 给 Codex 的首次任务与交接约定

建议在解压出的项目根目录打开 Codex，使其可以读取 CMakeLists.txt、src、samples、baseline、AGENTS.md 和本文。先保存原始版本，可初始化本地 Git 并提交 V0.8.3 基线（若已有仓库则使用现有仓库，不重置历史）。不要把旧机器的 build 目录当源码，不需要每次重新下载完整工程。

首次任务（可直接复制）：

> 请先阅读根目录 AGENTS.md 和 PROJECT_HANDOFF.md，以 V0.8.3 源码为唯一开发基线。先审查当前目录、模块依赖、现有测试与 JSON 数据契约，不要立即重写算法。在现有 Windows/MSYS2 UCRT64 环境尝试编译运行，并检查 baseline/v0.8.3 中四组输出。给出实际依赖图、架构问题清单、V0.8.4-A 的最小实施计划；然后优先建立不依赖 GUI 点击的回归测试入口及 CTest 目标。保持旧功能和 JSON 字段兼容，不改动识别阈值，不针对样例文件名写规则。完成后列出修改文件、执行命令、通过/失败/未执行的测试、遗留问题与下一步。若环境缺失，说明具体障碍，不宣称编译通过。

长期协作要求：用户尚无独立大型软件开发经验；先解释修改原因，优先直接编辑工程，提供精确命令；一次一个小版本，遇到报错先定位再改动。每次说明哪些已验证、哪些未验证，保留可回退版本。架构建议与实际源码有冲突时以源码和实测为准，先记录差异再决定是否调整。

证据索引：ImageRecognition_V0.8.3_source.zip 内 CMakeLists.txt、build_and_run.ps1、src/vision.h/.cpp、src/model.h/.cpp、src/mainwindow.h/.cpp、tests/model_builder_v083_test.cpp、docs/V081_CHANGELOG.md、V082_CHANGELOG.md、V083_CHANGELOG.md、V083_VALIDATION.md；四份 version=0.8.3 的原始输出（交接包 baseline/v0.8.3）；用户历次编译日志和截图；下游 RodStudioCpp v0.18.0 历史源码及示例。后续正式 schema、人工参考答案和版本路线均为本次提出的设计建议，不是已经落地的功能。
