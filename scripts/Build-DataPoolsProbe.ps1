param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-DataProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/data-pools-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/data-probe/functions.csv" | Set-Content "$out/functions.csv"
@(
    'data_auxiliary_pools_initialize,0x088F8F80,0x10C'
    'data_state_get,0x088FACF0,0xC'
) | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Data pools generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/data-pools-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Data pools compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/data-pools-probe.exe" $elf --data-pools
    if ($LASTEXITCODE -ne 10) { throw 'Data pools execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
