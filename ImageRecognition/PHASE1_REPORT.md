# 结构力学图片识别项目：第一阶段完整报告

交付日期：2026-11-29。应用版本：V0.8.4。交付提交：`6ba0d347b0018315b04b394f159c77967c535ea7`。

本报告合并操作说明、架构审查、最小重构计划、验证记录、测试说明和函数索引。相对文件链接指向源码压缩包中的文件；主要内容已全部收录在下文。

已验证：Linux 真实依赖、Release OCR 24/24、Debug 核心 19/19；无 OCR 16 项通过/4 项跳过。Windows/MSYS2 与 PowerShell 未验证。已知 OCR 缺陷仍保留。

# V0.8.4 开发基线：先从这里开始

本包在 V0.8.3 上小步改动，保持本地图像识别规则和旧 JSON 契约。已经补齐架构审查、共享识别流程、独立 JSON 导出、命令行入口和自动回归。仍然只生成需要人工核对的模型草案。

## 你现在需要做什么

1. 完整解压源码包，在 VS Code 打开里面的 `ImageRecognition_V0.8.4` 文件夹。
2. 确认资源管理器中能看到 `CMakeLists.txt`、`build_and_run.ps1`、`src`、`tests`、`samples`。
3. 在 VS Code 的 PowerShell 终端执行：

```powershell
Test-Path .\CMakeLists.txt
powershell -NoProfile -ExecutionPolicy Bypass -File .\build_and_run.ps1 -RequireOcr
```

第一行应为 True。第二行会配置、编译、跑测试，然后启动窗口。只想验证、不启动窗口：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build_and_run.ps1 -RequireOcr -NoLaunch
```

MSYS2 不在 C:\msys64 时追加 `-MSYS2Root "D:\msys64"`，用你的真实路径。

## 不打开窗口运行识别

先完成上述构建，在同一终端执行：

```powershell
$env:Path = "C:\msys64\ucrt64\bin;" + $env:Path
$env:TESSDATA_PREFIX = "C:\msys64\ucrt64\share\tessdata"
New-Item -ItemType Directory -Force .\results | Out-Null
.\build\recognition_cli.exe .\samples\sample_01_simply_supported.jpg --output .\results\sample_01.json --overlay .\results\sample_01.png --require-ocr
```

程序不会自动创建你指定的输出父目录。CLI 退出码：0 成功生成草案；2 参数/路径冲突；3 读图失败；4 要求 OCR 但不能初始化；5 写文件失败；6 处理异常。命令成功不代表工程参数已确认。

## 本次验证到什么程度

- Linux 真实 Qt6/OpenCV/Tesseract：Release 24/24 测试入口通过，包括可选同环境全 JSON 对比；Debug 无 GUI 19/19 通过。
- 无 OCR 构建：16 项通过，4 项 OCR 测试明确跳过；这种结果不算完整 OCR 验证。
- 四图重构前后完整 JSON 相同，最终预览像素相同。历史原图/输出的哈希不变。
- 当前环境第 03 图仍漏 C 标签，并将力偶 qa² 识别为 qa。已在报告中保留，不会因为测试通过而宣称识别正确。
- Windows/MSYS2/OpenCV5 与 PowerShell 脚本尚未在目标平台执行；本包是源码，不附未经验证的 Windows EXE。

## 文档位置

| 你想了解的内容 | 文件 |
| --- | --- |
| 为什么这样拆、有哪些问题 | [架构审查](docs/V084_ARCHITECTURE_REVIEW.md) |
| 每个函数调用谁 | [原版函数索引](docs/architecture/FUNCTIONS_V083.md)、[当前函数索引](docs/architecture/FUNCTIONS_V084.md) |
| 实际跑了什么、什么没跑 | [验证记录](docs/V084_VALIDATION.md) |
| 如何增加测试、如何处理旧错误 | [测试说明](docs/TESTING.md) |
| 哪些重构已做、下一步做什么 | [最小重构计划](docs/V084_MINIMAL_REFACTOR_PLAN.md) |
| 原项目历史和长期目标 | [交接文档](PROJECT_HANDOFF.md) |

以后修改尽量围绕一个问题，在测试通过后保存一个 Git 提交。本包附带可恢复的 Git 历史；不恢复 Git 也能直接编译。恢复方法见 `history/README.md`。


---

# V0.8.3 架构审查与 V0.8.4 实施结果

日期：2026-11-29。范围：单根近似水平梁的本地图片识别子系统。原始版本提交：`390eff9`；构建/单元基线检查点：`ef0f343`。本报告以实际源码、四张原图、八份机器输出（历史四份、本环境原版四份）和真实依赖测试为证据。

## 1. 审查结论

项目已经形成完整的候选识别和草案构建流程，值得保留。主要结构问题是职责集中、状态分散、数据边界不清和缺少可重复测试；当前并不需要重写算法。此次只提取共享流程与 JSON 组装、修复可选 OCR 的编译路径、补足自动测试，没有改变识别阈值或模型构建规则。

需要区分三件事：程序可以构建运行；重构前后行为一致；识别结果符合原图。前两项本次已有 Linux 实测证据，第三项仍有明确缺陷。所有结果仍是人工复核前的草案。

完整具名函数与调用表见 [原版函数索引](architecture/FUNCTIONS_V083.md) 和 [当前函数索引](architecture/FUNCTIONS_V084.md)。静态索引列出原版 92 个函数/构造函数定义；当前为 97 个。索引不把 lambda、Qt 信号和构造对象的隐式调用当作编译器解析结果。

## 2. 原版文件职责及依赖

原版生产源码为 7 个文件、4,847 行（4 个 .cpp 共 4,536 行，3 个头文件共 311 行）。

| 文件 | 实际职责 | 直接依赖与影响 |
| --- | --- | --- |
| `src/main.cpp` | QApplication、窗口入口 | MainWindow、Qt Widgets；没有业务逻辑 |
| `src/mainwindow.h` | 窗口操作与识别状态声明 | vision.h、model.h、Qt；同时保存原图、多个预览、五组结果和五个 has 标志 |
| `src/mainwindow.cpp` | ImagePane、按钮、识别编排、统计、图片/JSON 导出 | 全部识别函数、模型构建和绘制、Qt 文件与 JSON、OpenCV；原 JSON 函数占 463 行 |
| `src/vision.h` | 线段、交点、梁/支座、荷载、OCR 候选类型与公共函数 | OpenCV core、标准库；多个不相同领域共享同一个头文件 |
| `src/vision.cpp` | 几何预处理、支座分类、荷载检测、多路 OCR、关联、绘图、tessdata 定位 | OpenCV、Qt Core、Tesseract；2,482 行；OCR 缺少上下文时还会重新识别梁和荷载 |
| `src/model.h` | 节点/杆段/支座/荷载草案类型，构建及表达式接口 | 通过 vision.h 依赖 OpenCV 和候选枚举；尚不是独立力学领域模型 |
| `src/model.cpp` | 拓扑重建、补点、排序、尺寸/支座/荷载关联、警告、草案叠加图 | vision 类型、OpenCV imgproc；不依赖窗口，但混合重建与显示 |

构建和资料检查结果：

| 资料 | 检查结果 |
| --- | --- |
| `CMakeLists.txt` | 原版仅 GUI 目标；没有 CTest；C++17、Qt ≥6.4、OpenCV 4/5 分支；MSYS2 Tesseract 导入顺序已有历史修补 |
| `build_and_run.ps1` | 设置 MSYS2、PATH、英文 OCR 数据；配置、构建、启动；原版未执行测试 |
| `tests/model_builder_v083_test.cpp` | 3 个构造数据测试；未注册构建；assert 在 Release 可能不执行 |
| `samples/` | 4 张 JPEG 原图，尺寸分别 249×146、329×195、303×127、300×118 |
| `baseline/v0.8.3/` | 4 份 version=0.8.3 的 JSON；仅第 01/04 图有配套 PNG。02/03 的历史 PNG 缺失，未补造 |
| `docs/*.md`、预览图 | 全部历史版本说明、测试计划、验证记录已阅读；多项过去仅是 Python 原型或 OpenCV 桩检查，不能视为本次 C++ 运行证据 |
| `references/RodStudioCpp_v0.18.0_historical_source.zip` | 已检查目录、README/构建配置、model.h 和示例；是历史下游参考，未编译、未导入、未合并进本识别程序 |

## 3. 类、结构体和数据边界

| 类型 | 用途与引用规则 |
| --- | --- |
| MainWindow / ImagePane | 前者管理窗口状态与操作；后者持有 QImage、显示缩放、响应 resize。按钮通过 lambda 调用窗口私有方法，运行在 GUI 主线程 |
| LineSegment / LineIntersection / DetectionResult | 像素线段、线下标集合、预处理和绘图矩阵；不是结构杆件与物理连接 |
| HorizontalCandidate / SupportCandidate | 主梁候选评分与支座类型、证据、规则评分；依赖 SupportType |
| StructuralNode / MemberCandidate / StructureAnalysis | 原始几何节点、节点下标连接、选中主梁和支座候选；所有坐标均是像素 |
| LoadCandidate / LoadAnalysis | 荷载几何、重复箭头、原始杆件下标；LoadKind、LoadDirection、MomentSense 只表达候选类型/方向 |
| OcrTextCandidate / OcrAnalysis | 文本、显示文本、像素框、置信度、原始候选关联；OcrCategory 和 OcrAssociationType 决定类别及 ID 所属集合 |
| ModelDraftNode | 重建后节点；sourceNodeIndex=-1 表示没有原几何节点；origin 区分端点、荷载补点、尺寸推断等 |
| ModelDraftMember | 重建后杆段；sourceMemberIndex/segmentIndex 追踪来源；尺寸文本、表达式、来源与评分保留；像素长度不可当工程长度 |
| ModelDraftSupport | 原支座下标 → 重建后节点下标；未知关联为 -1 |
| ModelDraftLoad | 原荷载下标 → 重建节点/杆段与 OCR 候选；作用点、区间、表达式与方向保留 |
| StructuralModelDraft | 全部草案对象及 warnings；没有正式单位、材料、稳定对象 ID 或审核确认状态 |

关键约束：原始节点 `N*` 和草案节点 `N*` 是两个不同集合；原始杆件 `M*` 与草案 `MB*` 也不同。节点排序/新增后必须重新建立关联，不能沿用旧下标。内部计算分段点不等于内铰；当前没有因为补点而释放弯矩的逻辑。正式求解模型仍未建立。

## 4. 实际函数调用和数据流

原版“一键”顺序为 detectStructureLines → analyzeMainBeam → analyzeLoads → analyzeStructuralText → buildStructuralModelDraft → annotateModelDraftOverlay。线段检测结果没有直接传入主梁识别；二者分别从原图工作。OCR 内部如果缺少 beamFound 或荷载候选，会自行重跑上下文识别。

模型构建顺序必须保持：复制节点 → 按点力/力偶补点 → 排序 → 初次分段 → 尺寸比例补点 → 再排序和重建杆段 → 标签/尺寸关联 → 等像素长尺寸推断 → 支座关联 → 荷载关联 → 警告。第二次重建会先清空杆段；不能把两次调用误当成可以随意删除的重复逻辑。

当前实施后的主要依赖如下。图中的“草案类型”仍使用 OpenCV，尚未形成纯标准库 Domain。

```mermaid
flowchart TD
    UI["Qt 窗口"] --> W["RecognitionWorkflow"]
    CLI["命令行"] --> W
    UI --> J["JSON 导出"]
    CLI --> J
    W --> V["vision.cpp：识别候选"]
    W --> M["model.cpp：构建草案"]
    J --> T["vision.h / model.h：现有数据类型"]
    M --> T
    V --> T
```

| 新边界 | 输入 → 输出 | 本次决策 |
| --- | --- | --- |
| `application/recognition_workflow.*` | 原图 → RecognitionResult | 统一五个阶段和最终预览；不保存全局状态；不改识别调用顺序；空输入明确拒绝 |
| RecognitionResult | 候选、草案和预览 | 每次调用产生独立结果；cv::Mat 按 OpenCV 引用计数持有缓冲区 |
| `infrastructure/result_json.*` | ResultExportView → 原 JSON 对象/文件 | 原字段、中文说明、null 和关联格式保持；支持分步导出；QSaveFile 提交 JSON，减少写到一半损坏文件 |
| ResultExportView | 源路径、图像尺寸、结果引用/可选指针 | 只是本次调用的只读视图，不持久持有引用；不作为任意外部数据校验器 |
| `cli/main.cpp` | 图片路径和输出路径 → JSON/可选 PNG | 使用 QCoreApplication，不需要 GUI；中文图片路径经 QFile+imdecode；可要求 OCR 必须初始化 |
| `recognition_core` | CMake 静态库 | GUI、CLI、测试链接同一套实现；目前仍为一个核心编译目标，没有过早拆成大量小库 |

窗口仍保留旧分步操作及状态成员，避免一次移动全部界面代码。JSON 的 `version=0.8.3` 保留为原导出契约标记，应用/CMake/CLI 版本是 0.8.4；没有把新应用版本混进旧快照造成无关差异。

## 5. 架构问题与处置

| 优先级 | 发现及证据 | 本次/后续处理 |
| --- | --- | --- |
| P0 | “可选 OCR”关闭后仍有 recognizeOcrWords 等函数引用 tesseract 类型，真实编译失败 | 已保护整个 OCR 专用辅助区域；启用和关闭两种构建均实测 |
| P0 | GUI 独占流程和 463 行 JSON 组装，无法自动完整回归 | 已提取共享流程/序列化与 CLI；同环境四图完整 JSON 和预览逐像素一致 |
| P0 | 缺少自动测试；Release 下 assert 不可靠 | 已注册 CTest，换成 CHECK，并用故意失败用例验证 Release 检查有效 |
| P0 | 草案可能被误当可计算模型；像素/工程单位、连续分段/连接点未正式分型 | 保留 physical_units_known=false、physical_length=null、人工复核标记；正式模型与验证器留下一阶段 |
| P1 | raw_text 的证据链不完整：analyzeStructuralText 先覆盖 word.text，再将其赋给 candidate.rawText | 本次为保持旧契约与输出未改；下一步独立保存引擎原文、归一化内容和修改证据。不能声称现有 raw_text 一定是原始引擎输出 |
| P1 | 规则评分 0–1 与 OCR 0–100 混用，dimension_confidence 同字段来源不同 | 测试检查推断来源与 0.45；未来需显式 score_kind/范围，不能将两者直接比较或解释为准确率 |
| P1 | 表达式是有限字符串规则；缺少量纲检查；例如 0a 也会形成字符串表达式 | 不扩大解析范围、不臆造大小；正式模型验证时拒绝非正尺寸、未知量、错误量纲 |
| P1 | 多处投影、距离、文本大小写/归一化重复 | 已盘点，未直接合并。vision 与 model 的容差/返回值语义不同；待专门几何与文本测试后再逐一提取 |
| P1 | 五个 has 标志与多个预览/数据对象分散；异常时 WaitCursor、旧结果状态缺少统一处理 | 当前只共用“一键”流程；下一步设计阶段状态与错误边界，保持分步导出行为后再替换成员 |
| P1 | JSON 导出假定内部索引有效；并非完整 ModelValidator | 回归测试检查真实输出的引用、正长度、长度守恒、unknown/null、人工复核；生产校验器仍待实现 |
| P1 | saveResults 在 hasModelDraft 时保存 ocrAnalysis.annotated，而非窗口当前显示的最终草案叠加图 | 已记录为原有显示/保存不一致，未在这次架构提取中混改；CLI 的可选 PNG 保存最终预览 |
| P1 | OCR 受引擎/模型文件影响：sample03 力偶 qa² 在本环境原版变成 qa | 不归因于重构；保留准确缺陷登记和期望；不硬编码 qa²，也不删除失败事实 |
| P2 | 图像处理与绘图混合，头文件把候选/模型绑在 OpenCV 上 | 先保留接口；以后分别提取候选类型、绘图、重建，避免大规模目录迁移 |
| P2 | 主线程执行全部 OCR；多个阶段重复二值化，去重/合并存在高复杂度循环 | 未做性能承诺。后续先测耗时、噪声图和大图，再考虑缓存、后台执行或可取消任务 |

## 6. 数据集与质量判断

人工标注位于 `tests/annotations/`，按原图和交接第 5 节独立转录。标注包含 a 的坐标系数、连续梁约定、标签、尺寸、支座、荷载大小/方向/关联。当前标注状态为“初步人工核对，待项目所有者确认”，不能称为用户最终签字的真值。

历史机器 JSON、本环境未改算法的原版 JSON、人工参考分别保存。历史缺失 PNG 没有用新输出冒充。四图加独立生成的灰度/BGR/BGRA 水平线测试，只构成初步回归集；尚无新增独立真实教材图的泛化证据。

| 样例 | 原图参考 | 历史机器问题 | 本环境原版与重构版共同结果 |
| --- | --- | --- | --- |
| 01 | 3 点/2 段 a、3a；左铰右滚；右段 q；内点逆时针 qa² | 无本次确认的关键语义差异 | 与参考关键字段匹配；OCR 评分与历史略不同 |
| 02 | A,C,D,B；三段 a；C 铰、D 滚；左 q、B 点 qa、D 点顺时针 qa² | C 标签缺失 | C 已识别；其余关键关系保持 |
| 03 | A,C,D,B；三段 a；A 铰、D 滚；C 点 qa 和逆时针 qa²；右段 q | C 标签缺失，中间 a 为低分推断 | C 仍缺失，中间仍为推断；力偶大小变为 q*a，指数缺失 |
| 04 | A,C,B；2a、a；A 固定；左段 q；B 逆时针 qa² | B 力偶大小缺失 | 本环境恢复为 q*a^2；不视为本次重构的算法改进 |

已知缺陷登记在 `tests/known_issues.json`。只接受指定样例、指定字段、指定错误值；其他新差异使测试失败。`quality.json` 仍列出这些错误，测试通过意味着未产生未登记退化，不等于力学识别全部正确。

## 7. 下一步边界

本次已形成 V0.8.4-A 基线与 V0.8.4-B 的最小共享流程/JSON 提取。Windows/MSYS2/OpenCV5 的真实验收仍待执行。接下来优先确认本地回归结果和人工标注，再设计独立的草案校验器、来源/审核状态和正式模型数据契约；在这些边界明确之前，不增加斜梁、桁架或新 OCR 规则。

具体退出标准见 [最小重构计划](V084_MINIMAL_REFACTOR_PLAN.md)，运行证据见 [验证记录](V084_VALIDATION.md)。


---

# V0.8.4 最小重构计划与进度

原则：识别算法不改；不移动所有旧文件；不新增第三方运行框架；先建立可比较结果，再提取职责。每个可回退检查点先构建和测试，再提交。

| 步骤 | 具体改动 | 验证/退出标准 | 状态 |
| --- | --- | --- | --- |
| A1 保存基线 | 原始包导入 Git，samples/baseline 哈希清单 | 原始资源无修改，有独立原版源码可对比 | 完成：390eff9 |
| A2 架构审查 | 文件/类型/函数盘点、依赖图、风险清单、历史资料检查 | 区分现状和目标；不以桩或打包代替编译 | 完成 |
| A3 真实构建 | 准备现有开发依赖；记录原 CMake 失败；修复可选 OCR 条件编译；支持 pkg-config 发现 | Release 有 OCR 和无 OCR 都可编译；Windows 路径继续保留 | Linux 完成；Windows 待验收 |
| A4 模型测试 | 旧 3 项接 CTest、CHECK；表达式、补点合并、区间端点、推断正反例、长度守恒 | Release 检查有效，真实 OpenCV，未改 model.cpp | 完成：ef0f343 |
| B1 提取流程 | RecognitionWorkflow / RecognitionResult；窗口委托一键流程 | 同环境候选、模型、最终预览与原版一致 | 完成 |
| B2 提取 JSON | ResultExportView；make/writeLegacyResultJson；窗口委托导出 | 保留全部旧字段、null、原 ID 命名空间、分步版本；文件写失败可诊断 | 完成 |
| B3 非 GUI 入口 | recognition_cli，QCoreApplication，JSON/PNG，可要求 OCR | 不依赖 Widgets；中文路径、错误码、输入覆盖保护；真实四图 | 完成 |
| B4 回归与报告 | 四份历史候选重放、四份原版本环境候选重放、人工参考、严格同环境对比、已知缺陷清单 | 不读取标准答案来识别；新差异失败；旧错误单列；原图不覆盖 | 完成 |
| B5 目标机验收 | Windows/MSYS2 UCRT64 + OpenCV5 执行脚本；GUI 打开、识别、保存 | 全量构建测试通过，无新增未知差异；记录实际版本及数据文件 | 待用户目标环境执行 |

本次没有实施的后续事项：

1. **数据契约与校验**：明确像素/工程/符号坐标、连接点/计算分段、稳定 ID、未知状态、OCR 原文证据与规则评分类型；新增正式模型前先定义拒绝条件。
2. **继续解耦**：候选类型、几何辅助、绘图、模型重建分批提取；每次用四图重放与同环境对比验证。当前 model.cpp 与 vision.h 保留兼容接口。
3. **统一 UI 阶段状态**：替换分散标志，规范异常与光标恢复，修复 GUI 保存预览不一致；以单独小改动交付。
4. **人工校核及下游**：草案确认、正式模型、最新 RodStudio schema 和手算验收不在本次落地。
5. **识别优化**：新增独立真实样本，确认 OCR-001～004 与尺寸证据，再决定局部 OCR/尺寸线改进。不会为了四张图改变答案。

回退：原版 390eff9、A 检查点 ef0f343 均保留；交付压缩包附 `history/ImageRecognition_history.bundle`。Git bundle 的恢复方法见该目录说明。无需为了使用新源码先学习或恢复 Git。


---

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


---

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


---

# 函数与具名调用索引（390eff9）

共 4 个 .cpp、4536 行、92 个具名函数/构造函数定义。

此表按源码定义和函数体中的具名调用生成，包含 ImagePane 的类内方法；不是编译器调用图。
局部 lambda、Qt 信号分发、重载目标和间接调用由架构审查文档补充。条件编译分支均列出。

## src/main.cpp

14 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `main` | 5 | — |

## src/mainwindow.cpp

1155 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `supportTypeJson` | 33 | — |
| `supportTypeChinese` | 44 | — |
| `ImagePane` | 58 | — |
| `setImage` | 83 | `updatePixmap` |
| `resizeEvent` | 95 | `updatePixmap` |
| `updatePixmap` | 102 | — |
| `MainWindow::MainWindow` | 122 | `ImagePane`, `detectLines`, `generateModelDraft`, `openImage`, `recognizeLoads`, `recognizeStructure`, `recognizeText`, `saveResults`, `showPreprocessing` |
| `MainWindow::openImage` | 212 | `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::showPreprocessing` | 270 | `makeBinaryPreview`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::detectLines` | 284 | `detectStructureLines`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeStructure` | 321 | `analyzeMainBeam`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeLoads` | 390 | `analyzeLoads`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeText` | 440 | `analyzeStructuralText`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::generateModelDraft` | 509 | `analyzeLoads`, `analyzeMainBeam`, `analyzeStructuralText`, `annotateModelDraftOverlay`, `buildStructuralModelDraft`, `detectStructureLines`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::saveResults` | 601 | `writeImageUnicode`, `writeJson` |
| `MainWindow::updateInformation` | 650 | — |
| `MainWindow::matToImage` | 655 | — |
| `MainWindow::writeImageUnicode` | 677 | — |
| `MainWindow::writeJson` | 693 | `supportTypeChinese`, `supportTypeJson` |

## src/model.cpp

885 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `compactLower` | 22 | — |
| `distanceBetween` | 33 | — |
| `projectToSegment` | 39 | `distanceBetween` |
| `beamParameter` | 64 | — |
| `findNearestNode` | 78 | `distanceBetween` |
| `addLoadApplicationNode` | 95 | `distanceBetween` |
| `loadExpressionSpecificity` | 111 | `compactLower` |
| `createMembersFromSourceTopology` | 127 | `beamParameter`, `distanceBetween`, `projectToSegment` |
| `dimensionCoefficient` | 220 | `symbolicDimensionExpression` |
| `addDimensionInferredNodes` | 234 | `dimensionCoefficient`, `distanceBetween`, `projectToSegment` |
| `associateNodeLabels` | 354 | `findNearestNode` |
| `associateDimensions` | 384 | `projectToSegment`, `symbolicDimensionExpression` |
| `inferMissingDimensionsFromEqualPixelSegments` | 433 | `beamParameter` |
| `attachSupports` | 489 | `findNearestNode` |
| `membersIncidentToNode` | 511 | — |
| `membersOverlappingDistributedLoad` | 524 | `beamParameter`, `distanceBetween` |
| `attachLoads` | 553 | `findNearestNode`, `loadExpressionSpecificity`, `membersIncidentToNode`, `membersOverlappingDistributedLoad`, `projectToSegment`, `structuralLoadExpression` |
| `symbolicDimensionExpression` | 650 | `compactLower` |
| `structuralLoadExpression` | 666 | `compactLower` |
| `annotateModelDraftOverlay` | 683 | — |
| `buildStructuralModelDraft` | 734 | `addDimensionInferredNodes`, `addLoadApplicationNode`, `associateDimensions`, `associateNodeLabels`, `attachLoads`, `attachSupports`, `beamParameter`, `createMembersFromSourceTopology`, `distanceBetween`, `inferMissingDimensionsFromEqualPixelSegments`, `projectToSegment` |

## src/vision.cpp

2482 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `cross` | 43 | — |
| `dot` | 48 | — |
| `normalized` | 53 | — |
| `angleDifferenceRadians` | 63 | — |
| `segmentAngle` | 72 | — |
| `pointDistance` | 85 | — |
| `canMerge` | 91 | `angleDifferenceRadians`, `dot`, `normalized`, `pointDistance`, `segmentAngle` |
| `mergePair` | 140 | `dot`, `normalized` |
| `mergeCollinearSegments` | 170 | `canMerge`, `mergePair` |
| `findIntersections` | 190 | `cross`, `pointDistance` |
| `toGray` | 263 | — |
| `makeBinaryPreview` | 281 | `toGray` |
| `detectStructureLines` | 303 | `findIntersections`, `makeBinaryPreview`, `mergeCollinearSegments`, `pointDistance`, `toGray` |
| `hasInkNear` | 387 | — |
| `findSupportPatterns` | 404 | `hasInkNear` |
| `hasFixedEndBoundary` | 482 | — |
| `countSupportHorizontalBars` | 517 | — |
| `classifySupportCandidate` | 559 | `countSupportHorizontalBars` |
| `supportColor` | 591 | — |
| `supportShortLabel` | 602 | — |
| `addOrMergeNode` | 613 | — |
| `toBgrImage` | 631 | — |
| `analyzeMainBeam` | 646 | `addOrMergeNode`, `classifySupportCandidate`, `findSupportPatterns`, `hasFixedEndBoundary`, `makeBinaryPreview`, `pointDistance`, `supportColor`, `supportShortLabel`, `toBgrImage` |
| `findHorizontalLoadBlobs` | 857 | — |
| `inferArrowArmDirection` | 912 | — |
| `medianValue` | 939 | — |
| `verticalClusters` | 952 | — |
| `isNearSupport` | 1009 | `pointDistance` |
| `findOverlappingMembers` | 1021 | — |
| `drawLoadLabel` | 1046 | — |
| `analyzeLoads` | 1060 | `drawLoadLabel`, `findHorizontalLoadBlobs`, `findOverlappingMembers`, `inferArrowArmDirection`, `isNearSupport`, `makeBinaryPreview`, `medianValue`, `toBgrImage`, `verticalClusters` |
| `trimAscii` | 1478 | — |
| `compactOcrText` | 1486 | — |
| `lowerAscii` | 1508 | — |
| `isJoinableOcrPair` | 1517 | `compactOcrText` |
| `hasRaisedExponentTwo` | 1546 | `medianValue` |
| `recognizeOcrTextRegions` | 1667 | `recognizeOcrWords` |
| `recognizeCoupleFormulaRegions` | 1744 | `pointDistance`, `recognizeOcrWords` |
| `mergeOcrWords` | 1791 | `isJoinableOcrPair` |
| `recognizeOcrWords` | 1831 | `mergeOcrWords`, `trimAscii` |
| `hasMeaningfulSuperscriptDifference` | 1866 | — |
| `deduplicateOcrWords` | 1876 | `compactOcrText`, `hasMeaningfulSuperscriptDifference`, `lowerAscii` |
| `formatStructuralOcrDisplayText` | 1967 | `lowerAscii` |
| `classifyStructuralText` | 1985 | `lowerAscii` |
| `isNearLoadKind` | 2017 | `distancePointToSegment`, `pointDistance` |
| `normalizeStructuralOcrText` | 2038 | `compactOcrText`, `hasRaisedExponentTwo`, `isNearLoadKind`, `lowerAscii` |
| `distancePointToSegment` | 2089 | `dot`, `pointDistance` |
| `associateOcrCandidate` | 2101 | `distancePointToSegment`, `lowerAscii`, `pointDistance` |
| `locateTessdataDirectory` | 2203 | — |
| `ocrCategoryColor` | 2236 | — |
| `analyzeStructuralText` | 2248 | `analyzeLoads`, `analyzeMainBeam`, `associateOcrCandidate`, `classifyStructuralText`, `compactOcrText`, `deduplicateOcrWords`, `formatStructuralOcrDisplayText`, `locateTessdataDirectory`, `lowerAscii`, `mergeOcrWords`, `normalizeStructuralOcrText`, `ocrCategoryColor`, `pointDistance`, `recognizeCoupleFormulaRegions`, `recognizeOcrTextRegions`, `recognizeOcrWords`, `toBgrImage` |


---

# 函数与具名调用索引（current working tree）

共 7 个 .cpp、4659 行、97 个具名函数/构造函数定义。

此表按源码定义和函数体中的具名调用生成，包含 ImagePane 的类内方法；不是编译器调用图。
局部 lambda、Qt 信号分发、重载目标和间接调用由架构审查文档补充。条件编译分支均列出。

## src/application/recognition_workflow.cpp

20 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `RecognitionWorkflow::run` | 4 | `analyzeLoads`, `analyzeMainBeam`, `analyzeStructuralText`, `annotateModelDraftOverlay`, `buildStructuralModelDraft`, `detectStructureLines` |

## src/cli/main.cpp

92 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `absolutePath` | 15 | — |
| `main` | 22 | `absolutePath`, `run`, `writeLegacyResultJson` |

## src/infrastructure/result_json.cpp

505 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `supportTypeJson` | 10 | — |
| `supportTypeChinese` | 21 | — |
| `makeLegacyResultJson` | 33 | `supportTypeChinese`, `supportTypeJson` |
| `writeLegacyResultJson` | 492 | `makeLegacyResultJson` |

## src/main.cpp

14 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `main` | 5 | — |

## src/mainwindow.cpp

657 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `ImagePane` | 33 | — |
| `setImage` | 58 | `updatePixmap` |
| `resizeEvent` | 70 | `updatePixmap` |
| `updatePixmap` | 77 | — |
| `MainWindow::MainWindow` | 97 | `ImagePane`, `detectLines`, `generateModelDraft`, `openImage`, `recognizeLoads`, `recognizeStructure`, `recognizeText`, `saveResults`, `showPreprocessing` |
| `MainWindow::openImage` | 187 | `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::showPreprocessing` | 245 | `makeBinaryPreview`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::detectLines` | 259 | `detectStructureLines`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeStructure` | 296 | `analyzeMainBeam`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeLoads` | 365 | `analyzeLoads`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::recognizeText` | 415 | `analyzeStructuralText`, `matToImage`, `setImage`, `updateInformation` |
| `MainWindow::generateModelDraft` | 484 | `matToImage`, `run`, `setImage`, `updateInformation` |
| `MainWindow::saveResults` | 556 | `writeImageUnicode`, `writeJson` |
| `MainWindow::updateInformation` | 605 | — |
| `MainWindow::matToImage` | 610 | — |
| `MainWindow::writeImageUnicode` | 632 | — |
| `MainWindow::writeJson` | 648 | `writeLegacyResultJson` |

## src/model.cpp

885 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `compactLower` | 22 | — |
| `distanceBetween` | 33 | — |
| `projectToSegment` | 39 | `distanceBetween` |
| `beamParameter` | 64 | — |
| `findNearestNode` | 78 | `distanceBetween` |
| `addLoadApplicationNode` | 95 | `distanceBetween` |
| `loadExpressionSpecificity` | 111 | `compactLower` |
| `createMembersFromSourceTopology` | 127 | `beamParameter`, `distanceBetween`, `projectToSegment` |
| `dimensionCoefficient` | 220 | `symbolicDimensionExpression` |
| `addDimensionInferredNodes` | 234 | `dimensionCoefficient`, `distanceBetween`, `projectToSegment` |
| `associateNodeLabels` | 354 | `findNearestNode` |
| `associateDimensions` | 384 | `projectToSegment`, `symbolicDimensionExpression` |
| `inferMissingDimensionsFromEqualPixelSegments` | 433 | `beamParameter` |
| `attachSupports` | 489 | `findNearestNode` |
| `membersIncidentToNode` | 511 | — |
| `membersOverlappingDistributedLoad` | 524 | `beamParameter`, `distanceBetween` |
| `attachLoads` | 553 | `findNearestNode`, `loadExpressionSpecificity`, `membersIncidentToNode`, `membersOverlappingDistributedLoad`, `projectToSegment`, `structuralLoadExpression` |
| `symbolicDimensionExpression` | 650 | `compactLower` |
| `structuralLoadExpression` | 666 | `compactLower` |
| `annotateModelDraftOverlay` | 683 | — |
| `buildStructuralModelDraft` | 734 | `addDimensionInferredNodes`, `addLoadApplicationNode`, `associateDimensions`, `associateNodeLabels`, `attachLoads`, `attachSupports`, `beamParameter`, `createMembersFromSourceTopology`, `distanceBetween`, `inferMissingDimensionsFromEqualPixelSegments`, `projectToSegment` |

## src/vision.cpp

2486 行。

| 函数 | 定义行 | 项目内具名调用 |
| --- | ---: | --- |
| `cross` | 43 | — |
| `dot` | 48 | — |
| `normalized` | 53 | — |
| `angleDifferenceRadians` | 63 | — |
| `segmentAngle` | 72 | — |
| `pointDistance` | 85 | — |
| `canMerge` | 91 | `angleDifferenceRadians`, `dot`, `normalized`, `pointDistance`, `segmentAngle` |
| `mergePair` | 140 | `dot`, `normalized` |
| `mergeCollinearSegments` | 170 | `canMerge`, `mergePair` |
| `findIntersections` | 190 | `cross`, `pointDistance` |
| `toGray` | 263 | — |
| `makeBinaryPreview` | 281 | `toGray` |
| `detectStructureLines` | 303 | `findIntersections`, `makeBinaryPreview`, `mergeCollinearSegments`, `pointDistance`, `toGray` |
| `hasInkNear` | 387 | — |
| `findSupportPatterns` | 404 | `hasInkNear` |
| `hasFixedEndBoundary` | 482 | — |
| `countSupportHorizontalBars` | 517 | — |
| `classifySupportCandidate` | 559 | `countSupportHorizontalBars` |
| `supportColor` | 591 | — |
| `supportShortLabel` | 602 | — |
| `addOrMergeNode` | 613 | — |
| `toBgrImage` | 631 | — |
| `analyzeMainBeam` | 646 | `addOrMergeNode`, `classifySupportCandidate`, `findSupportPatterns`, `hasFixedEndBoundary`, `makeBinaryPreview`, `pointDistance`, `supportColor`, `supportShortLabel`, `toBgrImage` |
| `findHorizontalLoadBlobs` | 857 | — |
| `inferArrowArmDirection` | 912 | — |
| `medianValue` | 939 | — |
| `verticalClusters` | 952 | — |
| `isNearSupport` | 1009 | `pointDistance` |
| `findOverlappingMembers` | 1021 | — |
| `drawLoadLabel` | 1046 | — |
| `analyzeLoads` | 1060 | `drawLoadLabel`, `findHorizontalLoadBlobs`, `findOverlappingMembers`, `inferArrowArmDirection`, `isNearSupport`, `makeBinaryPreview`, `medianValue`, `toBgrImage`, `verticalClusters` |
| `trimAscii` | 1479 | — |
| `compactOcrText` | 1487 | — |
| `lowerAscii` | 1509 | — |
| `isJoinableOcrPair` | 1518 | `compactOcrText` |
| `hasRaisedExponentTwo` | 1547 | `medianValue` |
| `recognizeOcrTextRegions` | 1668 | `recognizeOcrWords` |
| `recognizeCoupleFormulaRegions` | 1745 | `pointDistance`, `recognizeOcrWords` |
| `mergeOcrWords` | 1792 | `isJoinableOcrPair` |
| `recognizeOcrWords` | 1832 | `mergeOcrWords`, `trimAscii` |
| `hasMeaningfulSuperscriptDifference` | 1867 | — |
| `deduplicateOcrWords` | 1877 | `compactOcrText`, `hasMeaningfulSuperscriptDifference`, `lowerAscii` |
| `formatStructuralOcrDisplayText` | 1968 | `lowerAscii` |
| `classifyStructuralText` | 1986 | `lowerAscii` |
| `isNearLoadKind` | 2018 | `distancePointToSegment`, `pointDistance` |
| `normalizeStructuralOcrText` | 2039 | `compactOcrText`, `hasRaisedExponentTwo`, `isNearLoadKind`, `lowerAscii` |
| `distancePointToSegment` | 2090 | `dot`, `pointDistance` |
| `associateOcrCandidate` | 2102 | `distancePointToSegment`, `lowerAscii`, `pointDistance` |
| `locateTessdataDirectory` | 2204 | — |
| `ocrCategoryColor` | 2237 | — |
| `analyzeStructuralText` | 2250 | `analyzeLoads`, `analyzeMainBeam`, `associateOcrCandidate`, `classifyStructuralText`, `compactOcrText`, `deduplicateOcrWords`, `formatStructuralOcrDisplayText`, `locateTessdataDirectory`, `lowerAscii`, `mergeOcrWords`, `normalizeStructuralOcrText`, `ocrCategoryColor`, `pointDistance`, `recognizeCoupleFormulaRegions`, `recognizeOcrTextRegions`, `recognizeOcrWords`, `toBgrImage` |
