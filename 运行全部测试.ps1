$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$python = Join-Path $root 'pc_app\.venv\Scripts\python.exe'
if (-not (Test-Path -LiteralPath $python)) {
    & (Join-Path $root 'setup_env.ps1')
}

Push-Location (Join-Path $root 'pc_app')
try {
    & $python run_tests.py
    if ($LASTEXITCODE -ne 0) { throw 'Desktop application tests failed.' }
} finally {
    Pop-Location
}

& (Join-Path $root 'scripts\build_firmware.ps1')
Write-Host 'All automated tests and the firmware build passed.' -ForegroundColor Green
