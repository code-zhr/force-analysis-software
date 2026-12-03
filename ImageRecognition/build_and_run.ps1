param(
    [string]$MSYS2Root = "C:\msys64",
    [switch]$NoLaunch,
    [switch]$RequireOcr,
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $projectRoot

$ucrt = Join-Path $MSYS2Root "ucrt64"
$bin = Join-Path $ucrt "bin"
$gcc = Join-Path $bin "g++.exe"
$cmakeExe = Join-Path $bin "cmake.exe"
$ninjaExe = Join-Path $bin "ninja.exe"
$ctestExe = Join-Path $bin "ctest.exe"

if (-not (Test-Path $gcc)) {
    Write-Host "g++.exe was not found: $gcc" -ForegroundColor Red
    Write-Host "Check your MSYS2 installation path."
    exit 1
}
if (-not (Test-Path $cmakeExe)) {
    Write-Host "cmake.exe was not found: $cmakeExe" -ForegroundColor Red
    exit 1
}
if (-not (Test-Path $ninjaExe)) {
    Write-Host "ninja.exe was not found: $ninjaExe" -ForegroundColor Red
    exit 1
}

$env:Path = $bin + ";" + $env:Path
$tesseractConfig = Join-Path $ucrt "lib\cmake\tesseract\TesseractConfig.cmake"
$tessdataDir = Join-Path $ucrt "share\tessdata"
$englishData = Join-Path $tessdataDir "eng.traineddata"
if (Test-Path $englishData) {
    # Tesseract's C++ API does not always infer the MSYS2 UCRT64 data path
    # from its compile-time default. Make the installed model directory explicit.
    $env:TESSDATA_PREFIX = $tessdataDir
    Write-Host "English OCR data found: $englishData" -ForegroundColor Green
} else {
    Write-Host "English OCR data file is missing: $englishData" -ForegroundColor Yellow
}
if (-not (Test-Path $tesseractConfig) -or -not (Test-Path $englishData)) {
    Write-Host "Tesseract OCR engine or English traineddata was not found." -ForegroundColor Yellow
    Write-Host "The project can still build without OCR, but the OCR button will not work." -ForegroundColor Yellow
    Write-Host "To enable OCR, open the MSYS2 UCRT64 terminal and run:" -ForegroundColor Yellow
    Write-Host "pacman -S mingw-w64-ucrt-x86_64-tesseract-ocr mingw-w64-ucrt-x86_64-tesseract-data-eng" -ForegroundColor Yellow
}
if ($RequireOcr -and -not (Test-Path $englishData)) {
    Write-Host "-RequireOcr needs eng.traineddata; OCR regression cannot run." -ForegroundColor Red
    exit 1
}
if (-not $SkipTests -and -not (Test-Path $ctestExe)) {
    Write-Host "ctest.exe was not found: $ctestExe" -ForegroundColor Red
    exit 1
}
$requireOcrValue = if ($RequireOcr) { "ON" } else { "OFF" }
$cmakePrefix = $ucrt.Replace('\', '/')
$gccForCMake = $gcc.Replace('\', '/')

# Use an argument array instead of PowerShell backtick line continuations.
$configureArgs = @(
    "-S", ".",
    "-B", "build",
    "-G", "Ninja",
    "-DCMAKE_BUILD_TYPE=Release",
    "-DCMAKE_PREFIX_PATH=$cmakePrefix",
    "-DCMAKE_CXX_COMPILER=$gccForCMake",
    "-DBUILD_TESTING=ON",
    "-DIMAGE_RECOGNITION_ENABLE_OCR=ON",
    "-DIMAGE_RECOGNITION_REQUIRE_OCR=$requireOcrValue",
    "-DIMAGE_RECOGNITION_STRICT_REFERENCE=OFF"
)

Write-Host "Configuring the project..." -ForegroundColor Cyan
& $cmakeExe @configureArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Building the project..." -ForegroundColor Cyan
& $cmakeExe --build build --parallel 4
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (-not $SkipTests) {
    Write-Host "Running unit, integration and regression tests..." -ForegroundColor Cyan
    & $ctestExe --test-dir build --output-on-failure
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
if ($NoLaunch) { exit 0 }

$exe = Join-Path $projectRoot "build\ImageRecognition.exe"
if (-not (Test-Path $exe)) {
    Write-Host "Build finished, but the executable was not found: $exe" -ForegroundColor Red
    exit 1
}

Write-Host "Starting ImageRecognition..." -ForegroundColor Green
& $exe
