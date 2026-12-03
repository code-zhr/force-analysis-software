$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot

$python = Join-Path $PSScriptRoot ".venv\Scripts\python.exe"
if (-not (Test-Path -LiteralPath $python)) {
    throw "没有找到项目虚拟环境。请先执行： .\setup.ps1"
}

Write-Host "[1/3] 检查 Python 环境..." -ForegroundColor Cyan
& $python --version
& $python -c "import platform; print(platform.architecture()[0], platform.machine())"
if ($LASTEXITCODE -ne 0) {
    throw "无法检查当前 Python 环境。"
}

Write-Host "[2/3] 安装 PaddlePaddle 3.3.0 CPU 版本..." -ForegroundColor Cyan
Write-Host "这一步会下载较大的运行库，请保持网络连接。" -ForegroundColor Yellow
& $python -m pip install paddlepaddle==3.3.0 -i https://www.paddlepaddle.org.cn/packages/stable/cpu/
if ($LASTEXITCODE -ne 0) {
    throw "PaddlePaddle 安装失败。请把完整报错发给 ChatGPT，不要删除 .venv。"
}

Write-Host "[3/3] 安装 PaddleOCR 3.x..." -ForegroundColor Cyan
& $python -m pip install -r requirements-detector.txt
if ($LASTEXITCODE -ne 0) {
    throw "PaddleOCR 安装失败。请把完整报错发给 ChatGPT。"
}

Write-Host "[检查] 验证 PaddlePaddle / PaddleOCR 导入..." -ForegroundColor Cyan
& $python -c "import paddle; print('PaddlePaddle', paddle.__version__); paddle.utils.run_check(); from paddleocr import TextDetection, TextRecognition; print('PaddleOCR TextDetection / TextRecognition 导入成功')"
if ($LASTEXITCODE -ne 0) {
    throw "依赖已安装，但验证失败。请把完整报错发给 ChatGPT。"
}

Write-Host "`n文字检测依赖安装完成。" -ForegroundColor Green
Write-Host '首次运行检测或识别时，如本机没有缓存，会下载相应模型权重。' -ForegroundColor Yellow
Write-Host "然后运行： .\run.ps1" -ForegroundColor Green
