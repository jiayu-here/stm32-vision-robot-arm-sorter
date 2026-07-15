$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$firmware = Join-Path $root 'firmware'
$sourceLink = Join-Path $env:LOCALAPPDATA 'robot_arm_f103_source'
$build = Join-Path $env:LOCALAPPDATA 'robot_arm_f103_build'
$output = Join-Path $firmware 'output'

foreach ($tool in @('cmake', 'ninja', 'arm-none-eabi-gcc', 'arm-none-eabi-objcopy')) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        throw "Missing build tool: $tool. See docs/03_installation_and_runtime.md."
    }
}

if (Test-Path -LiteralPath $sourceLink) {
    $item = Get-Item -LiteralPath $sourceLink -Force
    if ($item.LinkType -ne 'Junction') {
        throw "Refusing to replace a non-junction path: $sourceLink"
    }
    [System.IO.Directory]::Delete($sourceLink, $false)
}
New-Item -ItemType Junction -Path $sourceLink -Target $firmware | Out-Null
New-Item -ItemType Directory -Path $output -Force | Out-Null

cmake --fresh -S $sourceLink -B $build -G Ninja '-DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake' -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed.' }
cmake --build $build --parallel
if ($LASTEXITCODE -ne 0) { throw 'Firmware compilation failed.' }

foreach ($name in @('robot_arm_f103.elf', 'robot_arm_f103.hex', 'robot_arm_f103.bin', 'robot_arm_f103.map')) {
    Copy-Item -LiteralPath (Join-Path $build $name) -Destination (Join-Path $output $name) -Force
}
$elf = Join-Path $output 'robot_arm_f103.elf'
$sizeReport = @(& arm-none-eabi-size $elf) | ForEach-Object {
    if ($_ -match '^\s*\d+\s+\d+\s+\d+\s+\d+\s+[0-9A-Fa-f]+\s+.+$') {
        [regex]::Replace($_, '^(\s*\d+\s+\d+\s+\d+\s+\d+\s+[0-9A-Fa-f]+)\s+.*$', '$1' + "`trobot_arm_f103.elf")
    } else {
        $_
    }
}
$sizeReport | Set-Content -LiteralPath (Join-Path $output 'size.txt') -Encoding UTF8
$sizeReport | Write-Host
Write-Host "Firmware output: $output" -ForegroundColor Green
