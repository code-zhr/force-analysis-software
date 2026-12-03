# V0.7.1 编译修复记录

## 用户遇到的问题

在 MSYS2 UCRT64 下，CMake 能找到 Tesseract，但加载 `TesseractTargets.cmake` 时失败：

`The link interface of target "Tesseract::libtesseract" contains: OpenMP::OpenMP_CXX but the target was not found.`

## 原因

Tesseract 导出的 CMake target 在链接接口中引用 `OpenMP::OpenMP_CXX`。原工程在 `find_package(Tesseract CONFIG QUIET)` 前没有调用 `find_package(OpenMP)`，导致导入 Tesseract target 时依赖 target 尚未创建。

## 修复

1. 在加载 Tesseract 配置之前执行 `find_package(OpenMP QUIET COMPONENTS CXX)`。
2. 仅在 `OpenMP_CXX_FOUND` 时加载 Tesseract 配置。
3. 链接 `Tesseract::libtesseract` 时同时链接 `OpenMP::OpenMP_CXX`。
4. 若 OpenMP 不可用，保留非 OCR 功能的构建路径，并给出明确警告。
5. 更新程序窗口版本为 V0.7.1；OCR JSON 数据版本保持原样，避免改变已有数据格式。

## 验证边界

本次完成源码级 CMake 依赖顺序修复和 ZIP 完整性检查。当前执行环境不是用户的 Windows/MSYS2 UCRT64 环境，因此仍需用户在本机重新运行 `build_and_run.ps1` 验证实际 Qt/OpenCV/Tesseract 链接。


## V0.7.2 follow-up: CURL imported target

The MSYS2 Tesseract package also references `CURL::libcurl_shared`. CMake now discovers CURL before importing Tesseract, prefers the CURL config package, and provides a compatibility interface target when only `CURL::libcurl` is exposed. OCR is disabled gracefully if OpenMP or CURL is unavailable; the Qt/OpenCV application can still build.
