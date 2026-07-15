param(
    [Parameter(Mandatory = $true)][string]$Port,
    [int]$Camera = 0
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$python = Join-Path $root 'pc_app\.venv\Scripts\python.exe'
if (-not (Test-Path -LiteralPath $python)) {
    & (Join-Path $root 'setup_env.ps1')
}
$env:PYTHONPATH = Join-Path $root 'pc_app'
& $python -m arm_sorter --hardware --serial $Port --camera $Camera
