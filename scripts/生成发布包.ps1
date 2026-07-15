$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$releaseDir = Join-Path $root 'release'
$zip = Join-Path $releaseDir 'robot_arm_sorter_v1.0_source_and_docs.zip'
New-Item -ItemType Directory -Path $releaseDir -Force | Out-Null

if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
& tar.exe -a -c -f $zip --exclude='pc_app/.venv' --exclude='pc_app/**/__pycache__' --exclude='firmware/build*' --exclude='release' -C $root .
if ($LASTEXITCODE -ne 0) { throw 'Release package generation failed.' }
Write-Host "Release package: $zip" -ForegroundColor Green
