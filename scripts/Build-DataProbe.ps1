param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-DecodeIdleProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/data-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/decode-idle-probe/functions.csv" | Set-Content "$out/functions.csv"
@(
    'data_worker_entry,0x08932B54,0x50'
    'data_state_initialize,0x088FAB1C,0x8C'
    'data_state_construct,0x088FA958,0x1C4'
) | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Data probe generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/data-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Data probe compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/data-probe.exe" $elf --data-start
    if ($LASTEXITCODE -ne 10) { throw 'Data startup execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
