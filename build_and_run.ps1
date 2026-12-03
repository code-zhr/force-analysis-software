param(
    [string]$MSYS2Root = "C:\msys64",
    [string]$PythonExe = "",
    [switch]$NoLaunch,
    [switch]$SkipTests,
    [switch]$SkipLegacyUiTests
)
$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $projectRoot
$ucrt = Join-Path $MSYS2Root "ucrt64"
$bin = Join-Path $ucrt "bin"
$cmakeExe = Join-Path $bin "cmake.exe"
$gcc = Join-Path $bin "g++.exe"
$ctestExe = Join-Path $bin "ctest.exe"
foreach ($required in @($cmakeExe, $gcc, (Join-Path $bin "ninja.exe"))) {
    if (-not (Test-Path -LiteralPath $required)) { throw "Required program is missing: $required" }
}
if (-not $SkipTests -and -not (Test-Path -LiteralPath $ctestExe)) { throw "ctest.exe is missing: $ctestExe" }
$env:Path = $bin + ";" + $env:Path
$tessdata = Join-Path $ucrt "share\tessdata"
if (Test-Path -LiteralPath (Join-Path $tessdata "eng.traineddata")) { $env:TESSDATA_PREFIX = $tessdata }
if ($PythonExe) {
    if (-not (Test-Path -LiteralPath $PythonExe)) { throw "Python was not found: $PythonExe" }
    $env:RODSTUDIO_PYTHON = (Resolve-Path -LiteralPath $PythonExe).Path
}
$buildDir = "build-image-edition"
$testing = if ($SkipTests) { "OFF" } else { "ON" }
$uiTesting = if ($SkipLegacyUiTests) { "OFF" } else { "ON" }
$configureArgs = @(
    "-S", ".", "-B", $buildDir, "-G", "Ninja",
    "-DCMAKE_BUILD_TYPE=Release",
    "-DCMAKE_PREFIX_PATH=$($ucrt.Replace('\','/'))",
    "-DCMAKE_CXX_COMPILER=$($gcc.Replace('\','/'))",
    "-DRODSTUDIO_ENABLE_IMAGE_IMPORT=ON",
    "-DBUILD_TESTING=$testing",
    "-DRODSTUDIO_BUILD_INTERACTION_TESTS=$uiTesting",
    "-DIMAGE_RECOGNITION_BUILD_GUI=ON",
    "-DIMAGE_RECOGNITION_ENABLE_OCR=ON",
    "-DIMAGE_RECOGNITION_STRICT_REFERENCE=OFF"
)
& $cmakeExe @configureArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $cmakeExe --build $buildDir --parallel 4
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
if (-not $SkipTests) {
    & $ctestExe --test-dir $buildDir --output-on-failure
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
if ($NoLaunch) { exit 0 }
$exe = Join-Path $projectRoot "$buildDir\bin\RodStudioCpp.exe"
if (-not (Test-Path -LiteralPath $exe)) { throw "Build output was not found: $exe" }
& $exe
exit $LASTEXITCODE
