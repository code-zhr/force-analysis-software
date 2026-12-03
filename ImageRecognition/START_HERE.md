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
