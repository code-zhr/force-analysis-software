# V0.7 测试计划

1. 在 MSYS2 UCRT64 安装 Tesseract 与英文语言数据：
   `pacman -S mingw-w64-ucrt-x86_64-tesseract-ocr mingw-w64-ucrt-x86_64-tesseract-data-eng`
2. 在 VS Code PowerShell 中运行 `build_and_run.ps1`。
3. 分别打开四张 samples 图片，点击“识别文字（OCR）”。
4. 检查 `q`、`F=qa`、`M=qa²`、`a/2a/3a`、`A/B/C/D` 的候选框。
5. 检查底部统计和预览是否正常换行。
6. 点击“保存结果”，检查 PNG 与 JSON 是否同时生成。
7. 检查 JSON 的 `version` 为 `0.7.0`，并确认 `ocr_analysis.text_candidates` 包含原始文本、归一化文本、置信度、边界框和关联候选。
8. 故意卸载/不安装 Tesseract 后重新编译，确认程序仍能启动，并在点击 OCR 时给出依赖提示。

注意：当前自动化测试只检查源码结构和几何样例，不代表 OCR 在所有图片上达到确定准确率。
