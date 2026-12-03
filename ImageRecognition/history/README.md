# 开发历史恢复

源码可直接编译，不依赖此目录。ImageRecognition_history.bundle 是本次本地 Git 提交历史，不包含开发依赖或编译产物。

需要恢复成带历史的仓库时，在另一个空目录的上级执行：

```bash
git clone /完整路径/ImageRecognition_history.bundle ImageRecognition-with-history
```

克隆后可用 `git log --oneline` 查看原始 V0.8.3（390eff9）、构建与单元测试检查点（ef0f343）以及后续重构/文档提交。不要将 clone 的目标设置成已经有源码的非空目录。

Windows PowerShell 中给包含空格的 bundle 路径加引号即可。bundle 来自本地历史，没有推送到外部仓库。
