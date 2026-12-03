# V0.7.3 更新记录

## 修复内容

- 修复 `src/vision.cpp` 中 OCR 文字框合并条件的编译错误：`std::max(10, maxHeight * 0.70)` 的两个参数分别为 `int` 和 `double`，导致模板参数推导失败。
- 将整数常量 `10` 改为浮点常量 `10.0`，使两个参数统一为 `double`。该修改仅统一比较阈值的数值类型，不改变 OCR 单词合并规则的预期含义。
- 将 CMake 项目版本和程序窗口标题更新为 V0.7.3。

## 保持不变

- 不改变 OCR 文本识别、归一化、类别判断和最近邻关联算法。
- 不改变 JSON 数据字段及其版本号。
- 不改变 V0.7.2 已修复的 OpenMP/CURL/Tesseract CMake 依赖处理。

## 验证边界

- 已检查修改位置只命中一处，并完成源码包完整性检查。
- 当前执行环境没有用户 Windows/MSYS2 UCRT64 的 Qt6、OpenCV 5 和 Tesseract 开发环境，不能在此处代替用户完成完整 Windows 编译；仍需在用户电脑运行 `build_and_run.ps1` 验证。
