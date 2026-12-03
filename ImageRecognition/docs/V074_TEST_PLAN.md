# V0.7.4 OCR 测试计划

请在 Windows 上编译运行后，依次对 samples 中四张图片点击“识别文字（OCR）”。

重点记录：

| 图片 | 重点检查 |
|---|---|
| sample_01_simply_supported.jpg | `qa²` 是否恢复为 `qa2`；顶部 `q`、尺寸 `3a` 是否出现；是否重复框选 |
| sample_02_overhanging_beam.jpg | `q`、`F=qa`、`M=qa²` 是否有候选；端部公式是否误识别 |
| sample_03_point_and_uniform.jpg | 集中力附近公式与右侧 `q` 是否被分开识别；尺寸是否漏检 |
| sample_04_cantilever.jpg | 左侧均布载荷 `q` 和端部 `qa²` 是否被误合并 |

每张图请同时记录候选文本、置信度和是否存在重复框。置信度只表示 OCR 引擎对文字结果的估计，不是工程参数准确率。
