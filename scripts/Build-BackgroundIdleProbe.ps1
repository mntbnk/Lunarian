param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-BackgroundStartProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/background-idle-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/background-start-probe/functions.csv" | Set-Content "$out/functions.csv"
@('background_process,0x08931CD8,0x70','queue_cleanup,0x08A28848,0xC8','queue_value_at,0x08A2D350,0x2C','queue_node_at,0x08A2D2FC,0x54') | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Background idle generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/background-idle-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Background idle compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/background-idle-probe.exe" $elf --background-idle
    if ($LASTEXITCODE -ne 10) { throw 'Background idle execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
