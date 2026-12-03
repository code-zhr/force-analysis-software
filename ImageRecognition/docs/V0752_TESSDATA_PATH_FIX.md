# V0.7.5.2 Tesseract 英文模型路径修复

## 问题

MSYS2 UCRT64 中已经安装 `mingw-w64-ucrt-x86_64-tesseract-data-eng`，且 `tesseract --list-langs` 能列出 `eng`，但 GUI 通过 `TessBaseAPI::Init(nullptr, "eng", ...)` 初始化失败。原因是 Tesseract C++ API 的默认数据目录不一定与当前 MSYS2 安装前缀一致。

## 修改

1. OCR 初始化前检查 `TESSDATA_PREFIX`、程序目录下的 `tessdata`、程序目录下的 `share/tessdata` 和默认 MSYS2 UCRT64 数据目录。
2. 只有确认 `eng.traineddata` 存在后才调用 `TessBaseAPI::Init`。
3. 将找到的 tessdata 目录显式传入 `Init`，不再依赖编译时默认路径。
4. `build_and_run.ps1` 会在英文模型存在时自动设置 `TESSDATA_PREFIX`，并显示检查到的文件位置。
5. 如果初始化失败，界面会区分“文件不存在”和“文件已找到但初始化失败”。

## 用户验证

在 VS Code PowerShell 中运行：

```powershell
cd "D:\ImageRecognition_V0.7.5.2"
powershell -NoProfile -ExecutionPolicy Bypass -File .\build_and_run.ps1
```

启动脚本应显示 `English OCR data found: C:\msys64\ucrt64\share\tessdata\eng.traineddata`。随后在程序中点击“识别文字（OCR）”。

本次源码已完成静态检查和打包检查；Windows/MSYS2 实际编译及 OCR 运行仍需在用户电脑验证。
