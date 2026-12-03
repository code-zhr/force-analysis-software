# V0.4 编译错误修复记录

## 问题

在 `src/vision.cpp` 的 `analyzeMainBeam()` 中，将 `SupportCandidate` 对象直接传给了
`addOrMergeNode()`。该函数第二个参数要求 `const cv::Point2f&`，而支座候选的坐标保存在
`SupportCandidate::point` 成员中，因此会出现类型不匹配错误。

## 修复

将：

```cpp
addOrMergeNode(result.nodes, support, false, true, nodeTolerance);
```

改为：

```cpp
addOrMergeNode(result.nodes, support.point, false, true, nodeTolerance);
```

这只修复编译时的类型错误，不改变支座分类算法本身。

## 验证状态

- 已核对 `SupportCandidate` 定义，确认坐标字段为 `point`。
- 已修正对应调用并检查压缩包内容。
- 尚需在 Windows + MSYS2 + Qt6/OpenCV 环境中重新编译和运行验证。
