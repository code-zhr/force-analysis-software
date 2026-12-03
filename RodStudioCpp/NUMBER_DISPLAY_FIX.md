> 历史版本说明。当前版本为 v0.6.0，编译启动见 Windows启动说明.md，符号荷载操作见 SYMBOLIC_GUIDE.md，弯矩图操作见 MOMENT_GUIDE.md，剪力图操作见 SHEAR_GUIDE.md。

# v0.2.3：移除 MOC 依赖，保留独立数字输入框

用户录屏确认：正在运行 v0.2.1，杆件长度和方向角可见，四个坐标输入框仍然空白；点击输入框能看到聚焦边框。v0.2.1 对样式的修改未解决该 Windows 环境中的显示问题。

## 本次构建修复

v0.2.2 在用户 Windows 的 AutoMoc 步骤失败，日志中的中文源路径显示乱码。新控件没有自定义信号或元对象属性，已移除不需要的 Q_OBJECT 并关闭 CMAKE_AUTOMOC，并使用 C++ 类型检查查找输入框。

脚本会自动把编译所需文件复制到纯英文目录，避开原生构建工具对中文路径的处理问题。原源码和模型不用移动或删除。

## 数字输入框

- 所有坐标和荷载数值框改用独立的 QLineEdit 文本框，移除 QDoubleSpinBox 及其内部嵌套编辑框。
- 一个输入框直接负责数字显示、光标、选择和键盘输入。
- 初始零显示为 0；去掉多余的末尾零，最多保留 7 位小数。
- 保留数值范围校验；空白、单独的负号或越界值不能提交，会给出提示。
- 节点坐标、杆件端点、坐标绘杆、集中力、均布荷载、力偶的输入全部替换；节点荷载的只读坐标也使用相同的显示控件。
- 增加在输入焦点内键入、直接用鼠标点击更新、粘贴、小键盘输入、保存并重开后的显示检查。
- 检查整个父窗口里显示的输入框，避免只单独绘制子控件造成验证遗漏。

## 在 VS Code 中编译运行

1. 保存旧模型为 JSON，并关闭旧程序。
2. 将本 ZIP 完整解压到一个新文件夹。本包直接包含 CMakeLists.txt、src 和 build_and_run.ps1。
3. VS Code → 文件 → 打开文件夹，打开该目录。
4. VS Code → 终端 → 新建终端，选 PowerShell，运行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build_and_run.ps1
```

脚本沿用 C:\msys64\ucrt64 编译环境，并自动复制所需源码到同一磁盘的纯英文目录。若源码在 D:\杆\第五版，实际构建目录为 D:\RodStudioCppBuild\v023\build。

如果 VS Code 打开的是外层目录，可以直接在终端粘贴：

```powershell
$rodScript = Get-ChildItem -LiteralPath . -Filter build_and_run.ps1 -File -Recurse | Select-Object -First 1
if ($rodScript) {
    powershell -NoProfile -ExecutionPolicy Bypass -File $rodScript.FullName
} else {
    Write-Host "请先完整解压本次 v0.2.3 源码包，再打开解压目录。"
}
```

启动后确认窗口标题包含 v0.2.3。通过 Ctrl+O 打开原有模型，点选节点或杆件查看数值；修改后点击更新，Ctrl+S 保存。

下次启动：如果源码原来放在 D 盘，可直接在 VS Code 的 PowerShell 终端运行：

```powershell
$env:Path = "C:\msys64\ucrt64\bin;" + $env:Path
& "D:\RodStudioCppBuild\v023\build\RodStudioCpp.exe"
```

重新编辑原源码后，再运行 build_and_run.ps1，脚本会更新副本并重新构建。

## 验证范围

实际构建和界面测试环境仍为 Linux。尚未在用户 Windows 系统上运行 v0.2.3，不能保证 Windows 显示问题已经验证解决；需要运行此新版确认。测试详情见 VERIFICATION.md。
