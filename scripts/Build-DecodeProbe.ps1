param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-MediaProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/decode-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/disc-probe/functions.csv" | Set-Content "$out/functions.csv"
@(
    'decode_worker_entry,0x08932BA4,0x50'
    'decode_state_initialize,0x088FB818,0xA0'
    'decode_state_construct,0x088FB76C,0xAC'
) | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Decode probe generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/decode-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'Decode probe compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/decode-probe.exe" $elf --decode-start
    if ($LASTEXITCODE -ne 10) { throw 'Decode startup execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
