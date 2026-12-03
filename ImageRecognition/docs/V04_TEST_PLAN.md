# V0.4 测试计划

按顺序执行：打开图片 → 检测线段与交点 → 识别结构与支座 → 保存结果。

| 样例 | 预期支座类型候选 | 预期数量 | 检查重点 |
|---|---|---:|---|
| sample_01_simply_supported.jpg | 左固定铰、右滚动 | 2 | 左侧 P、右侧 R |
| sample_02_overhanging_beam.jpg | C 固定铰、D 滚动 | 2 | C 点 P、D 点 R |
| sample_03_point_and_uniform.jpg | A 固定铰、D 滚动 | 2 | A 点 P、D 点 R；C 仍是荷载作用位置，不因荷载自动变成支座节点 |
| sample_04_cantilever.jpg | A 固定端 | 1 | 固定端 F |

以上是按当前内置样例图进行的算法预检目标，不是已完成的 Windows C++ 实机测试结果。

若结果不符合预期，请保存对应的 `_structure.png` 和 `.json`，并将两份文件发回。重点核对 JSON 的 `structure_analysis.support_position_candidates`：`type`、`confidence` 和 `evidence`。
