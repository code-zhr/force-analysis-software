# V0.8.0 本机测试计划

## 一、编译测试

在 VS Code PowerShell 终端：

```powershell
cd "D:\ImageRecognition_V0.8.0"
powershell -NoProfile -ExecutionPolicy Bypass -File .\build_and_run.ps1
```

确认 CMake 找到 Qt6、OpenCV、Tesseract，且最终出现程序窗口。

## 二、四张内置样例测试

每张图片打开后，直接点击“一键生成模型草案”。不必手动逐个点击前面的识别按钮。

| 样例 | 重点检查 |
|---|---|
| `sample_01_simply_supported.jpg` | 主梁、两端支座、均布载荷、`qa2` / `q`、`a` / `3a` |
| `sample_02_overhanging_beam.jpg` | 悬臂段/外伸段、两个支座、均布载荷、集中力、力偶及 `a` 尺寸链 |
| `sample_03_point_and_uniform.jpg` | 集中力、均布载荷、力偶、节点 C/D 与三段尺寸 |
| `sample_04_cantilever.jpg` | 固定端、均布载荷作用区间、端部力偶、`2a` 和 `a` |

## 三、JSON 检查

点击“保存结果”，除 PNG 外应生成同名 JSON。检查顶层是否存在 `model_draft`，并检查：

- `nodes`：节点坐标、节点标签和支座关联；
- `members`：起终节点、`length_px`、`symbolic_length`；
- `supports`：支座类型、关联节点或 null；
- `loads`：荷载类型、方向、作用位置、关联杆件、符号表达式；
- `warnings`：明确说明人工复核、像素坐标和未知物理单位。

## 四、必须报告的问题

1. 是否能成功编译和打开程序；
2. 四张图中主梁、节点、杆件数量是否合理；
3. 支座是否关联到正确节点；
4. 均布载荷、集中力、力偶是否关联到正确文字；
5. `a`、`2a`、`3a` 是否关联到正确杆件；
6. JSON 是否成功保存，是否包含 `model_draft`。

不要仅根据识别框旁边的 OCR 百分数判断工程准确率。
