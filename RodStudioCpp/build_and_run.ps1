# Run in VS Code PowerShell: powershell -NoProfile -ExecutionPolicy Bypass -File .\build_and_run.ps1
param([switch]$BuildOnly)
$ErrorActionPreference = "Stop"
$rodOriginalSource = $PSScriptRoot
$rodQtDirectory = "C:\msys64\ucrt64"
$env:Path = "$rodQtDirectory\bin;" + $env:Path
$rodPrefix = $rodQtDirectory.Replace('\', '/')

if (-not (Test-Path -LiteralPath "$rodQtDirectory\bin\g++.exe")) {
    throw "找不到 C:\msys64\ucrt64\bin\g++.exe，请确认使用的是原来的 MSYS2 UCRT64 环境。"
}
foreach ($rodTool in @("cmake", "ninja")) {
    if (-not (Get-Command $rodTool -ErrorAction SilentlyContinue)) {
        throw "找不到 $rodTool，请在原来能够编译的 VS Code 终端中运行此脚本。"
    }
}

# Keep both the source passed to native build tools and its build directory ASCII.
$rodDriveRoot = [System.IO.Path]::GetPathRoot($rodOriginalSource)
$rodWorkRoot = Join-Path $rodDriveRoot "RodStudioCppBuild\v0180"
$rodBuildSource = Join-Path $rodWorkRoot "source"
$rodBuildDirectory = Join-Path $rodWorkRoot "build"
New-Item -ItemType Directory -Path $rodBuildSource -Force | Out-Null
$rodInputFiles = @()
foreach ($rodEntry in @("CMakeLists.txt", "RodStudioCpp.pro")) {
    $rodInputFiles += Get-Item -LiteralPath (Join-Path $rodOriginalSource $rodEntry)
}
foreach ($rodEntry in @("src", "tests", "examples")) {
    $rodInputFiles += Get-ChildItem -LiteralPath (Join-Path $rodOriginalSource $rodEntry) -File -Recurse
}
foreach ($rodInputFile in $rodInputFiles) {
    $rodRelative = $rodInputFile.FullName.Substring($rodOriginalSource.Length).TrimStart('\')
    $rodOutputFile = Join-Path $rodBuildSource $rodRelative
    $rodOutputParent = [System.IO.Path]::GetDirectoryName($rodOutputFile)
    New-Item -ItemType Directory -Path $rodOutputParent -Force | Out-Null
    if ($rodInputFile.FullName -ne $rodOutputFile) {
        Copy-Item -LiteralPath $rodInputFile.FullName -Destination $rodOutputFile -Force
    }
}
Set-Location -LiteralPath $rodBuildSource
Write-Host "原源码目录：$rodOriginalSource"
Write-Host "正在构建杆间 v0.18.0：$rodBuildSource"
& cmake -S . -B $rodBuildDirectory -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$rodPrefix" "-DCMAKE_CXX_COMPILER=$rodPrefix/bin/g++.exe" -DBUILD_TESTING=OFF
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& cmake --build $rodBuildDirectory --target RodStudioCpp --parallel 4
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$rodExe = Join-Path $rodBuildDirectory "RodStudioCpp.exe"
if (-not (Test-Path -LiteralPath $rodExe)) { throw "没有找到构建后的程序：$rodExe" }
Write-Host "构建完成。程序窗口标题应为 v0.18.0。"
Write-Host "启动位置：$rodExe"
if (-not $BuildOnly) { & $rodExe }
