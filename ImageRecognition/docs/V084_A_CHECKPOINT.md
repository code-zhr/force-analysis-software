# V0.8.4-A 第一检查点（2026-11-29）

原始提交 `390eff9` 保留完整 V0.8.3 交接包。先阅读三份根文档、全部当前源码和历史版本文档，再执行真实构建。

- 初始环境没有 CMake/Ninja/开发头文件；在工作目录准备真实 Debian 开发包，未使用 OpenCV 桩。
- 原始 CMake 配置在 Linux 不发现仅有 pkg-config 的 Tesseract，回退到无 OCR 后，vision.cpp:1662 起未保护的 Tesseract 类型导致编译失败。
- 第一变更：修正 OCR 条件编译；保留 MSYS2 导入顺序并增加 pkg-config 发现；创建静态核心库、CTest；将旧测试 assert 换成 Release 仍有效的 CHECK，并增加 9 组数据契约用例。
- Release，无 OCR：GUI 与核心编译通过，3 个 CTest 通过。
- Release，有 OCR：在补齐 libarchive 开发文件后，GUI 与核心编译通过，3 个 CTest 通过。
- 原始 OCR 源码通过独立测试驱动（GCC -fno-access-control，仅测试访问窗口私有入口）运行 MainWindow::generateModelDraft/writeJson；Qt 使用 offscreen 插件。四图几何候选与历史 JSON 相同；OCR 有环境差异，见最终验证记录。
- 本检查点不改变识别阈值、模型构建算法、JSON 字段和历史原图/输出。

下一检查点：在上述基线上抽离共享流程与原样 JSON 组装，建立无需 GUI 的端到端入口、四图候选重放和回归门槛；再比较同环境原始输出，确保提取未改变行为。此项属于 V0.8.4-B 的最小部分，正式模型/校核/算法优化继续留后。
