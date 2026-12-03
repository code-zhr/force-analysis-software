# V0.8.1 本机测试计划

## 1. 编译运行

在 VS Code 的 PowerShell 终端中进入解压后的项目目录：

```powershell
cd "D:\ImageRecognition_V0.8.1"
powershell -NoProfile -ExecutionPolicy Bypass -File .\build_and_run.ps1
```

如果项目解压在其他位置，请把 `cd` 后面的路径换成实际路径。启动脚本会自动配置 CMake、编译并运行程序。

## 2. 必测样例

打开 `samples` 文件夹中的图片，逐张点击“一键生成模型草案”，再点击“保存结果”导出 JSON。

| 样例 | 重点检查 | 预期结构草案 |
|---|---|---|
| sample_01_simply_supported.jpg | 两端支座、荷载与尺寸 | 保留已识别支座节点和荷载关系 |
| sample_02_overhanging_beam.jpg | 左侧均布荷载、D 点力偶、B 点集中力 | 4 个节点、3 段杆件；q 只关联 A-C；D 点力偶关联 D 节点；B 点力关联 B 节点 |
| sample_03_point_and_uniform.jpg | C 点集中力和力偶、D-B 段均布荷载 | 补充 C 点内部节点；形成 A-C、C-D、D-B 三段杆件；q 只关联 D-B；C 点集中力和力偶关联 C 节点 |
| sample_04_cantilever.jpg | 固定端、均布荷载区间、端部力偶、2a/a | 检查固定端节点与荷载区间是否合理 |

## 3. sample_03 重点核对

- `model_draft.nodes` 中是否有位于原图 C 点附近的内部节点；
- `model_draft.members` 是否有三段：A-C、C-D、D-B；
- A-C、C-D、D-B 的 `symbolic_length` 是否尽可能分别关联到 `a`；
- 集中力和力偶的 `application_node_id` 是否指向 C 点节点；
- 集中力和力偶的 `member_ids` 是否包含 C 点相邻的两段杆件；
- 均布载荷 `member_ids` 是否只包含 D-B。

注意：样例 OCR 可能漏掉中间的尺寸 `a`，所以即使拓扑分成三段，也不保证三段尺寸都能自动识别。

## 4. sample_02 重点核对

- 节点是否为 A、C、D、B 四个；
- 杆件是否为 A-C、C-D、D-B 三段；
- 均布载荷 q 是否只关联 A-C；
- D 点力偶是否关联 D 节点，公式是否优先保留 `Mc=qa²`；
- B 点集中力是否关联 B 节点。

## 5. 请反馈

请把以下内容发回：

1. 是否成功编译并启动；
2. sample_02 和 sample_03 的新叠加图；
3. 新导出的两个 JSON；
4. 如果编译失败，复制终端从第一条 `error:` 开始的完整报错。

当前版本仍是候选模型生成器，不要把 JSON 直接当作已确认的力学计算输入。
