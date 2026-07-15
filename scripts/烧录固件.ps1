param(
    [ValidateSet('SWD', 'UART')][string]$Interface = 'SWD',
    [string]$Port = 'COM1'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$binary = Join-Path $root 'firmware\output\robot_arm_f103.bin'
$cliCandidates = @(
    'D:\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe',
    'C:\Program Files\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe'
)
$cli = $cliCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (-not $cli) { throw 'STM32_Programmer_CLI.exe was not found. Install STM32CubeProgrammer.' }
if (-not (Test-Path -LiteralPath $binary)) { & (Join-Path $root 'scripts\build_firmware.ps1') }

if ($Interface -eq 'SWD') {
    & $cli -c port=SWD -w $binary 0x08000000 -v -rst
} else {
    & $cli -c "port=$Port" br=115200 -w $binary 0x08000000 -v -rst
}
if ($LASTEXITCODE -ne 0) { throw 'Programming failed. Check BOOT0, wiring, and interface parameters.' }
