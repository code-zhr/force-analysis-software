# V0.7.5.1 编译修复说明

## 原始报错

在 OpenCV 5.0.0 下，编译 `src/vision.cpp` 时出现：

- `cv::boundingRect` is not a member of `cv`
- `cv::contourArea` is not a member of `cv`

这不是 Tesseract 安装问题，也不是用户环境配置错误。

## 原因

OpenCV 5 将二维计算几何 API（包括 `boundingRect`、`contourArea`）迁移到新的 `geometry` 模块。原代码只包含 `imgproc.hpp`，且 CMake 未链接 `opencv_geometry`。

## 修复

1. `vision.cpp` 在 `CV_VERSION_MAJOR >= 5` 时包含 `<opencv2/geometry.hpp>`。
2. CMake 在检测到 OpenCV 5 或更高版本时，将 `opencv_geometry` 加入链接库。
3. OpenCV 4 仍使用原有的 `imgproc` 实现，不强制链接 geometry。

## 验证边界

- 已检查源码修改位置、版本条件、CMake 链接配置和 ZIP 文件完整性。
- 当前执行环境没有用户 Windows/MSYS2 UCRT64 + Qt6 + OpenCV 5.0.0 的完整工具链，不能声称已完成该环境下的 GUI 编译验证。
- 请在 Windows 上运行 `build_and_run.ps1` 做最终验证。
