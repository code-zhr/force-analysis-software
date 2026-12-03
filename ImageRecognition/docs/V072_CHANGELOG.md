# V0.7.2 更新记录

本版本针对 V0.7.1 在用户 MSYS2 UCRT64 环境中出现的 CMake 依赖导入错误进行修复。

- 在导入 Tesseract 配置前查找 OpenMP 和 CURL。
- 优先使用 CURL config package 提供的 `CURL::libcurl_shared`。
- 当环境只提供 `CURL::libcurl` 时，建立兼容接口目标供 Tesseract 导入配置引用。
- 如果 OpenMP 或 CURL 不可用，则关闭本地 OCR，保留 Qt/OpenCV 图像识别程序的构建能力。

注意：本版本完成源码与打包检查；完整 Windows/MSYS2 编译仍需在用户电脑上验证。
