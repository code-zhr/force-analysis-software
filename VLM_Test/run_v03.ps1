param(
    [switch]$Check,
    [string]$Config = ""
)

$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot
$python = Join-Path $PSScriptRoot ".venv\Scripts\python.exe"
if (-not (Test-Path -LiteralPath $python)) {
    throw "Missing .venv. Run .\setup.ps1 and .\setup_detector.ps1 first."
}
$runner = Join-Path $PSScriptRoot "run_v03.py"
$runnerArgs = @()
if ($Check) { $runnerArgs += "--check" }
if ($Config) { $runnerArgs += @("--config", $Config) }
& $python $runner @runnerArgs
if ($LASTEXITCODE -ne 0) {
    throw "V0.3.1 exited with code $LASTEXITCODE. Read the [FAIL] messages or results_v03/summary_v03.json."
}
