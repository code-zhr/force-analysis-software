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
