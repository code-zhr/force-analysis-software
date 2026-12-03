# ImageRecognition — Codex 开发约定

- 首先阅读 PROJECT_HANDOFF.md；实际源码和测试结果优先于文档中的目标设计。
- 基线 V0.8.3。完全本地运行，C++17 / Qt6 / OpenCV / Tesseract；不接外部 AI API，不未经同意引入大型依赖或重写项目。
- 当前范围是单根近似水平梁；先固定基线和测试，后小步重构，再做正式模型与人工校核。保留旧 JSON 兼容性。严禁用文件名或固定样例答案作弊。
- 区分像素、工程单位、符号坐标；区分结构连接点与计算分段点；未确认识别候选不得直接进入求解器。保留 OCR 原文、来源、置信度和未知值，不臆造缺失参数。
- samples/ 原图与 baseline/v0.8.3/ 历史输出是只读回归资料，不能覆盖。机器输出不是人工真值。先根据交接文档第5节建立独立人工标注，再新增独立样本。
- 优先使用现有 build_and_run.ps1；Windows/MSYS2 UCRT64 默认 C:\msys64。检查真实依赖；不要将 ZIP 检查或桩测试说成完整编译/端到端验证。
- 每个变更保持最小范围；记录修改文件、原因、执行的命令、测试通过/失败/未执行情况、已知问题、启动方法。不要删除用户现有工作或重置 Git 历史。
- 首次接手任务：V0.8.4-A 基线与测试。先阅读代码并实际尝试构建；完善单元测试和非 GUI 回归入口，识别算法不变。后续 V0.8.4-B 再抽离流程与序列化。

## V0.8.4 当前检查点（2026-11-29）

- A 的 Linux 基线与测试已建立；B 的共享 RecognitionWorkflow、旧 JSON 组装和 CLI 已提取。先看 docs/V084_ARCHITECTURE_REVIEW.md、docs/V084_VALIDATION.md、docs/TESTING.md；不要重复大规模重构。
- 应用版本 0.8.4，旧 JSON version 保留 0.8.3。src/model.cpp 未改算法；src/vision.cpp 仅增加 OCR 条件编译保护与无 OCR 分支的未使用参数标记。
- tests/reference/v083-linux 是本环境原版机器输出，tests/annotations 是初步人工参考，tests/known_issues.json 是精确缺陷登记。生产识别不得读取这些答案。不可为了测试通过自动扩展已知问题例外。
- build_and_run.ps1 默认构建和执行测试；-RequireOcr 同时要求开发依赖和可运行 OCR，-NoLaunch 只验证。Windows/MSYS2 尚未在本次环境执行，不能宣称目标机通过。
- samples/、baseline/v0.8.3/ 继续只读；所有新输出写 build/test-results 或另建 results 目录。下一步先做目标机验收、确认人工标注和草案数据校验设计。
