$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot

Write-Host "[1/3] 检查 Python..." -ForegroundColor Cyan
$py = Get-Command py -ErrorAction SilentlyContinue
if (-not $py) {
    throw "没有找到 Python Launcher（py）。请先安装 Python 3.10 或更高版本，并勾选 Python Launcher。"
}

if (-not (Test-Path -LiteralPath ".\.venv\Scripts\python.exe")) {
    Write-Host "[2/3] 创建独立虚拟环境..." -ForegroundColor Cyan
    & py -3 -m venv .venv
    if ($LASTEXITCODE -ne 0) {
        throw "创建 Python 虚拟环境失败，请检查 Python 安装。"
    }
}

Write-Host "[3/3] 安装界面依赖..." -ForegroundColor Cyan
& .\.venv\Scripts\python.exe -m pip install --upgrade pip
if ($LASTEXITCODE -ne 0) {
    throw "升级 pip 失败，请检查网络连接或 Python 环境。"
}

& .\.venv\Scripts\python.exe -m pip install -r requirements.txt
if ($LASTEXITCODE -ne 0) {
    throw "安装项目依赖失败，请检查网络连接。"
}

Write-Host "`n安装完成。下一步运行： .\run.ps1" -ForegroundColor Green
