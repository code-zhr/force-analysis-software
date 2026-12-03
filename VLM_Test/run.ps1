$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot

$python = Join-Path $PSScriptRoot ".venv\Scripts\python.exe"
if (-not (Test-Path -LiteralPath $python)) {
    Write-Host "尚未安装运行环境，先执行 setup.ps1。" -ForegroundColor Yellow
    throw "缺少 .venv。请先运行： .\setup.ps1"
}

$main = Join-Path $PSScriptRoot "main.py"
& $python $main
if ($LASTEXITCODE -ne 0) {
    throw "测试程序异常退出，退出代码：$LASTEXITCODE"
}
