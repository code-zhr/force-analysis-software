# V0.8.3 验证记录

## 已完成的独立模型逻辑测试

在 Linux 工作容器中，使用轻量 OpenCV 接口桩仅编译 `src/model.cpp`，运行两项回归测试：

1. `sample_03` 风格的三段梁：左右两段 OCR 均为 `a`，中间段 OCR 缺失，且三段像素长度接近。结果：中间段被标为 `a`，来源为 `equal_pixel_length_inference_candidate`，`dimensionCandidateIndex=-1`；两侧仍保持 `ocr` 来源。
2. `sample_04` 风格的节点标签：OCR 原始候选为小写 `c`。结果：模型节点标签规范为大写 `C`。
3. `sample_04` 风格的尺寸比例：`2a` 与 `a` 位于同一未分段梁段。结果：仍按 2:1 推断一个内部节点，生成 `2*a`、`a` 两段，且内部标签为 `C`。

测试输出：

```text
PASS: missing middle a inferred only as a geometry candidate
PASS: lowercase OCR node label c normalized to C
PASS: 2a:a split preserved and internal C label normalized
```

## 尚未完成的验证

当前工作容器没有 Qt6、完整 OpenCV 和 Tesseract 开发环境，因此没有完成：

- 完整 GUI 的 CMake 配置与编译；
- Tesseract 局部公式 OCR 的实际运行；
- 四张原始图片在 V0.8.3 下的完整 JSON/叠加图回归。

因此，V0.8.3 的局部 OCR 改动属于已写入源码、尚待 Windows 本机实测的功能，不能视为已验证识别成功。
