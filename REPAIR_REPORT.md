# RodStudio_LocalSuite_v0.1.1 定向修复记录

日期：2026-12-02

## 修复依据

根据用户提供的 Windows PowerShell 构建日志：

- CMake 配置和 99/99 个构建步骤完成，程序及测试目标成功链接。
- 36 个 CTest 测试组中，35 组通过；唯一失败组为 `interaction_tests`。
- 216 项交互测试中有 11 项失败，失败均来自公共辅助函数 `numericVisible()` 的 `numeric digits not painted` 断言。
- 11 条失败日志的文本全部为 `1`，且检测到 11～12 个深色像素。原断言要求至少 3 列深色像素，因此窄数字 `1` 会被误判为空白。日志并未证明这些输入框实际没有绘制数字。

## 修改内容

### 1. 修正数字显示测试的误判

文件：`RodStudioCpp/tests/interaction_tests.cpp`

- 截图前清除输入框焦点，避免把光标当作数字笔画。
- 将横向像素列阈值由 `3 * devicePixelRatio` 调整为 `1 * devicePixelRatio`。
- 保留最小深色像素面积阈值 `8 * scale * scale`，因此空白输入框不会仅凭一个微小像素就通过。
- 失败日志增加 `columns`，便于继续诊断字体和 DPI 差异。
- 将交互测试中 `QDragEnterEvent` / `QDragMoveEvent` 的位置参数改为 `QPointF`，对应 Qt 6 的新构造函数，消除原日志中的过时构造函数弃用警告。

这不是删除测试或跳过测试，而是让测试接受数字 `1` 的正常窄字形，同时仍检查实际绘制像素。

### 2. 消除 Canvas 选择路径中的临时对象生命周期警告

文件：`RodStudioCpp/src/canvas.cpp`

- 将条件表达式中创建的临时 `QVector<Selection>` 改为具名局部变量。
- 选择内容仍按原逻辑构造，再交给 `choose()`；不改变选择行为。

### 3. 调整 Qt 字体回退

文件：`RodStudioCpp/src/window.cpp`

- 移除逗号分隔的 CSS 风格字体族列表 `Microsoft YaHei, Noto Sans CJK SC, sans-serif`。
- Qt 样式表不应依赖浏览器 CSS 的多字体族回退语法；现在只设置字号和颜色，字体族交由 Qt/操作系统的默认字体与中文回退机制选择。
- 该修改用于降低 `FT_New_Face failed with index 0 : 2` 这类字体族解析/字体文件定位警告的风险。当前执行环境没有 Qt，尚不能实测该警告是否完全消失。

### 4. 标记修复版本

文件：根目录 `CMakeLists.txt`、`RodStudioCpp/src/main.cpp`

- 工程版本和应用程序版本统一更新为 `0.1.1`，便于与原始 V0.1.0 区分。

## 验证状态

已完成：

- 对照用户日志确认 11 条失败均为 `text=1`，且已有 11～12 个深色像素。
- 源码静态检查确认上述三处修改已写入。
- 原始识别模块、V0.3 OCR 源码、样例和历史 JSON 未作修改。

尚未完成：

- 当前修复执行环境没有 Qt6 CMake 开发包，尝试配置时在 `find_package(Qt6 6.4)` 处停止，因此无法在此环境重新编译或运行 Qt 交互测试。
- 需要在用户的 Windows + MSYS2 UCRT64 环境运行完整构建与 36 组 CTest。不能把预期通过写成已经通过。

## Windows 验证步骤

在解压后的工程根目录 PowerShell 中执行：

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\build_and_run.ps1
```

该命令默认重新配置、编译、运行完整 CTest，并在通过后启动 RodStudio。不要添加 `-SkipTests` 或 `-SkipLegacyUiTests`，以便验证本次修复的交互测试。

如果仍有失败，请保留完整输出，重点检查新的 `Numeric paint` 日志是否同时包含 `ink` 和 `columns`。
